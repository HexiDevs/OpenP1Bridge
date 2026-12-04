import { readFile } from "node:fs/promises";
import { dirname, join } from "node:path";
import { fileURLToPath } from "node:url";
import satori from "satori";
import { html } from "satori-html";
import { Resvg } from "@resvg/resvg-js";

const root = dirname(fileURLToPath(import.meta.url));
const asset = (...parts) => join(root, "assets", ...parts);

export const WIDTH = 1920;
export const HEIGHT = 1080;

const dataUri = (buffer, type) =>
	`data:${type};base64,${buffer.toString("base64")}`;

const imageMime = (buffer) => {
	if (
		buffer
			.subarray(0, 8)
			.equals(
				Buffer.from([0x89, 0x50, 0x4e, 0x47, 0x0d, 0x0a, 0x1a, 0x0a]),
			)
	) {
		return "image/png";
	}
	if (buffer[0] === 0xff && buffer[1] === 0xd8 && buffer[2] === 0xff) {
		return "image/jpeg";
	}
	if (
		buffer.subarray(0, 4).toString() === "RIFF" &&
		buffer.subarray(8, 12).toString() === "WEBP"
	) {
		return "image/webp";
	}
	return "application/octet-stream";
};

const photoNames = [
	"openp1bridge.jpg",
	"openp1bridge.jpeg",
	"openp1bridge.png",
	"openp1bridge.webp",
];

async function readPhoto() {
	for (const dir of [join(root, "..", "photos"), join(root, "assets")]) {
		for (const name of photoNames) {
			try {
				return await readFile(join(dir, name));
			} catch {
				// try the next candidate
			}
		}
	}
	throw new Error("Could not find photos/openp1bridge.{jpg,jpeg,png,webp}");
}

const STYLE = `
  .canvas {
    position: relative;
    display: flex;
    width: ${WIDTH}px;
    height: ${HEIGHT}px;
    overflow: hidden;
    background: #ffffff;
    font-family: Inter;
  }
  .photo {
    position: absolute;
    top: 0;
    left: 0;
    width: ${WIDTH}px;
    height: ${HEIGHT}px;
    object-fit: cover;
  }
  .logo-mark {
    position: absolute;
    top: 40px;
    left: 52px;
    width: 220px;
    height: 77px;
  }
  .footer {
    position: absolute;
    left: 0;
    right: 0;
    bottom: 0;
    height: 300px;
    display: flex;
    flex-direction: column;
    justify-content: flex-end;
    padding: 0 80px 40px;
    background: linear-gradient(180deg, rgba(255, 255, 255, 0) 0%, rgba(255, 255, 255, 0.92) 18%, #ffffff 36%, #ffffff 100%);
  }
  .works {
    display: flex;
    justify-content: center;
    margin-bottom: 30px;
    font-size: 22px;
    font-weight: 800;
    letter-spacing: 0.16em;
    color: #111111;
  }
  .row {
    display: flex;
    flex-direction: row;
    align-items: center;
    justify-content: space-between;
  }
  .left {
    display: flex;
    flex-direction: row;
    align-items: center;
    gap: 48px;
  }
  .right {
    display: flex;
    flex-direction: row;
    align-items: center;
  }
  .p1 {
    font-size: 60px;
    font-weight: 800;
    letter-spacing: -0.04em;
    color: #0c3b2a;
  }
  .slimme {
    display: flex;
    flex-direction: row;
    align-items: center;
    gap: 16px;
  }
  .slimme__name {
    font-size: 34px;
    font-weight: 700;
    letter-spacing: -0.02em;
    color: #111111;
  }
`;

export async function renderSvg() {
	const [
		photo,
		regular,
		semibold,
		bold,
		extrabold,
		logoMark,
		homewizard,
		homeassistant,
		slimmemeter,
		solaredge,
	] = await Promise.all([
		readPhoto(),
		readFile(asset("fonts", "inter-latin-400-normal.woff")),
		readFile(asset("fonts", "inter-latin-600-normal.woff")),
		readFile(asset("fonts", "inter-latin-700-normal.woff")),
		readFile(asset("fonts", "inter-latin-800-normal.woff")),
		readFile(asset("openp1bridge-logo.svg")),
		readFile(asset("logos", "homewizard.svg")),
		readFile(asset("logos", "homeassistant.svg")),
		readFile(asset("logos", "slimmemeter.svg")),
		readFile(asset("logos", "solaredge.svg")),
	]);

	const photoUri = dataUri(photo, imageMime(photo));
	const logoMarkUri = dataUri(logoMark, "image/svg+xml");
	const homewizardUri = dataUri(homewizard, "image/svg+xml");
	const homeassistantUri = dataUri(homeassistant, "image/svg+xml");
	const slimmemeterUri = dataUri(slimmemeter, "image/svg+xml");
	const solaredgeUri = dataUri(solaredge, "image/svg+xml");

	return satori(
		html` <style>
				${STYLE}
			</style>
			<div class="canvas">
				<img
					class="photo"
					src="${photoUri}"
					width="${WIDTH}"
					height="${HEIGHT}"
				/>
				<img
					class="logo-mark"
					src="${logoMarkUri}"
					width="220"
					height="77"
				/>

				<div class="footer">
					<div class="works">WORKS WITH</div>
					<div class="row">
						<div class="left">
							<div class="p1">P1</div>
							<img
								src="${homewizardUri}"
								width="377"
								height="58"
							/>
							<img
								src="${homeassistantUri}"
								width="410"
								height="58"
							/>
							<div class="slimme">
								<img
									src="${slimmemeterUri}"
									width="58"
									height="58"
								/>
								<div class="slimme__name">SlimmeLezer</div>
							</div>
						</div>
						<div class="right">
							<img
								src="${solaredgeUri}"
								width="274"
								height="58"
							/>
						</div>
					</div>
				</div>
			</div>`,
		{
			width: WIDTH,
			height: HEIGHT,
			fonts: [
				{ name: "Inter", data: regular, weight: 400, style: "normal" },
				{ name: "Inter", data: semibold, weight: 600, style: "normal" },
				{ name: "Inter", data: bold, weight: 700, style: "normal" },
				{
					name: "Inter",
					data: extrabold,
					weight: 800,
					style: "normal",
				},
			],
			embedFont: true,
		},
	);
}

export async function renderPng() {
	const svg = await renderSvg();
	const png = new Resvg(svg, {
		fitTo: { mode: "width", value: WIDTH },
	})
		.render()
		.asPng();
	return Buffer.from(png);
}
