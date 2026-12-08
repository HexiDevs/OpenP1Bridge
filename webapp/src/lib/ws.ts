/**
 * JSON-RPC 2.0 over WebSocket client for the OpenP1Bridge firmware.
 *
 * The device exposes a single `/ws` endpoint (see firmware/main/websocket.c).
 * Every message is a JSON-RPC 2.0 object:
 *   - the browser sends `{jsonrpc:"2.0", id, method, params}`
 *   - the device replies `{jsonrpc:"2.0", id, result | error}`
 *   - the device may push `{jsonrpc:"2.0", method, params}` notifications
 *
 * Usage:
 *   bridgeClient.connect();
 *   const status = await bridgeClient.call<BridgeStatus>('get_status');
 *   const off = bridgeClient.on('settings', (params) => { ... });
 */

export interface JsonRpcError {
	code: number;
	message: string;
	data?: unknown;
}

interface JsonRpcResponse {
	jsonrpc: '2.0';
	id: number | null;
	result?: unknown;
	error?: JsonRpcError;
}

interface JsonRpcNotification {
	jsonrpc: '2.0';
	method: string;
	params?: unknown;
}

export type ConnectionState = 'connecting' | 'open' | 'closed';

type NotificationHandler = (params: unknown) => void;
type ConnectionHandler = (state: ConnectionState) => void;

interface PendingCall {
	resolve: (value: unknown) => void;
	reject: (reason: Error) => void;
}

const RECONNECT_BASE_MS = 500;
const RECONNECT_MAX_MS = 10_000;
// The firmware pushes a `status` notification every ~3 s, which keeps the link
// visibly alive. A connection that stays silent for longer than this is dead —
// most often a half-open socket left behind by a reboot, which the browser never
// reports as closed — so we tear it down ourselves and let the reconnect loop
// run.
const HEARTBEAT_INTERVAL_MS = 4_000;
const HEARTBEAT_TIMEOUT_MS = 10_000;
// When the link goes quiet (notably while the lock screen is up, since the
// device sends no status then) nudge it with a `ping`. The reply refreshes
// `lastActivity`, so the link stays alive without the server pushing a frame
// every few seconds.
const PING_AFTER_MS = 7_000;

function resolveUrl(): string {
	const env = (import.meta as { env?: Record<string, string | undefined> }).env;
	if (env?.VITE_WS_URL) {
		return env.VITE_WS_URL;
	}
	if (typeof window === 'undefined') {
		return 'ws://localhost/ws';
	}
	const proto = window.location.protocol === 'https:' ? 'wss' : 'ws';
	return `${proto}://${window.location.host}/ws`;
}

export class BridgeClient {
	private ws: WebSocket | null = null;
	private readonly url: string;
	private nextId = 1;
	private readonly pending = new Map<number, PendingCall>();
	private readonly notifications = new Map<string, Set<NotificationHandler>>();
	private readonly connectionHandlers = new Set<ConnectionHandler>();
	private reconnectAttempts = 0;
	private reconnectTimer: ReturnType<typeof setTimeout> | null = null;
	private heartbeatTimer: ReturnType<typeof setInterval> | null = null;
	private lastActivity = 0;
	private manualClose = false;
	private state: ConnectionState = 'closed';

	constructor(url: string = resolveUrl()) {
		this.url = url;
	}

	get connectionState(): ConnectionState {
		return this.state;
	}

	/** Open the connection (idempotent). Reconnects automatically on failure. */
	connect(): void {
		if (typeof window === 'undefined') return;
		this.manualClose = false;
		this.open();
	}

	private open(): void {
		if (
			this.ws &&
			(this.ws.readyState === WebSocket.OPEN || this.ws.readyState === WebSocket.CONNECTING)
		) {
			return;
		}

		this.setState('connecting');
		const ws = new WebSocket(this.url);
		this.ws = ws;
		this.lastActivity = Date.now();
		this.startHeartbeat();

		ws.onopen = () => {
			if (this.ws !== ws) return;
			this.reconnectAttempts = 0;
			this.lastActivity = Date.now();
			this.setState('open');
		};
		ws.onmessage = (event) => {
			if (this.ws !== ws) return;
			this.lastActivity = Date.now();
			this.handleMessage(event.data);
		};
		ws.onclose = () => {
			// Ignore the delayed close event of a socket we already replaced.
			if (this.ws !== ws) return;
			this.ws = null;
			this.stopHeartbeat();
			this.setState('closed');
			this.rejectAll(new Error('connection closed'));
			if (!this.manualClose) this.scheduleReconnect();
		};
	}

	private startHeartbeat(): void {
		this.stopHeartbeat();
		this.heartbeatTimer = setInterval(() => this.checkLiveness(), HEARTBEAT_INTERVAL_MS);
	}

	private stopHeartbeat(): void {
		if (this.heartbeatTimer) {
			clearInterval(this.heartbeatTimer);
			this.heartbeatTimer = null;
		}
	}

	private checkLiveness(): void {
		const ws = this.ws;
		if (!ws || ws.readyState !== WebSocket.OPEN) return;

		// No traffic (status push, command reply) for too long: treat the link
		// as dead even if the browser still believes it is open. The periodic
		// `status` push refreshes `lastActivity`, so a half-open socket that
		// silently swallows frames times out here.
		const idle = Date.now() - this.lastActivity;
		if (idle > HEARTBEAT_TIMEOUT_MS) {
			this.dropConnection();
			return;
		}

		// Quiet link (e.g. the lock screen): probe with a ping; the reply lands
		// in the message handler and resets `lastActivity`.
		if (idle > PING_AFTER_MS) {
			void this.call('ping').catch(() => {});
		}
	}

	/** Discard the current socket and reconnect, without waiting for onclose. */
	private dropConnection(): void {
		const ws = this.ws;
		this.ws = null;
		this.stopHeartbeat();
		this.setState('closed');
		this.rejectAll(new Error('connection lost'));

		if (ws) {
			// Detach first so the browser's delayed close event is a no-op.
			ws.onopen = null;
			ws.onmessage = null;
			ws.onclose = null;
			ws.onerror = null;
			try {
				ws.close();
			} catch {
				// The socket is being discarded anyway.
			}
		}

		if (!this.manualClose) this.scheduleReconnect();
	}

	private scheduleReconnect(): void {
		if (this.reconnectTimer) return;
		const delay = Math.min(RECONNECT_MAX_MS, RECONNECT_BASE_MS * 2 ** this.reconnectAttempts);
		this.reconnectAttempts += 1;
		this.reconnectTimer = setTimeout(() => {
			this.reconnectTimer = null;
			this.open();
		}, delay);
	}

	private handleMessage(data: unknown): void {
		if (typeof data !== 'string') return;

		let message: unknown;
		try {
			message = JSON.parse(data);
		} catch {
			return;
		}
		if (!message || typeof message !== 'object') return;

		const id = (message as JsonRpcResponse).id;
		if (typeof id === 'number') {
			const response = message as JsonRpcResponse;
			const call = this.pending.get(id);
			if (!call) return;
			this.pending.delete(id);
			if (response.error) {
				call.reject(new Error(response.error.message));
			} else {
				call.resolve(response.result);
			}
			return;
		}

		const notification = message as JsonRpcNotification;
		if (typeof notification.method === 'string') {
			const handlers = this.notifications.get(notification.method);
			if (handlers) {
				for (const handler of handlers) handler(notification.params);
			}
		}
	}

	/** Send a request and resolve with its result (rejects on JSON-RPC error). */
	call<T = unknown>(method: string, params?: unknown): Promise<T> {
		return new Promise<T>((resolve, reject) => {
			const ws = this.ws;
			if (!ws || ws.readyState !== WebSocket.OPEN) {
				reject(new Error('not connected'));
				return;
			}
			const id = this.nextId++;
			this.pending.set(id, { resolve: resolve as (value: unknown) => void, reject });
			ws.send(JSON.stringify({ jsonrpc: '2.0', id, method, params: params ?? {} }));
		});
	}

	/** Fire-and-forget notification (no response expected). */
	notify(method: string, params?: unknown): void {
		const ws = this.ws;
		if (!ws || ws.readyState !== WebSocket.OPEN) return;
		ws.send(JSON.stringify({ jsonrpc: '2.0', method, params: params ?? {} }));
	}

	/** Subscribe to server-pushed notifications. Returns an unsubscribe fn. */
	on(method: string, handler: NotificationHandler): () => void {
		let handlers = this.notifications.get(method);
		if (!handlers) {
			handlers = new Set();
			this.notifications.set(method, handlers);
		}
		handlers.add(handler);
		return () => handlers.delete(handler);
	}

	/** Observe connection state changes. Returns an unsubscribe fn. */
	onConnection(handler: ConnectionHandler): () => void {
		this.connectionHandlers.add(handler);
		handler(this.state);
		return () => this.connectionHandlers.delete(handler);
	}

	private setState(state: ConnectionState): void {
		if (this.state === state) return;
		this.state = state;
		for (const handler of this.connectionHandlers) handler(state);
	}

	private rejectAll(error: Error): void {
		for (const call of this.pending.values()) call.reject(error);
		this.pending.clear();
	}

	/** Stop reconnecting and close the socket. */
	close(): void {
		this.manualClose = true;
		if (this.reconnectTimer) {
			clearTimeout(this.reconnectTimer);
			this.reconnectTimer = null;
		}
		this.stopHeartbeat();
		this.ws?.close();
		this.ws = null;
	}
}

export const bridgeClient = new BridgeClient();
