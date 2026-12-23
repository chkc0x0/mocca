#!/usr/bin/env node

import { createServer } from "node:http";
import {
	existsSync,
	readFileSync,
	writeFileSync,
	mkdirSync,
	readdirSync,
} from "node:fs";
import { dirname, join, resolve } from "node:path";
import { fileURLToPath } from "node:url";
import puppeteer from "puppeteer";

import { PAGE } from "./fixture.mjs";
import { cases } from "./cases.mjs";

const here = dirname(fileURLToPath(import.meta.url));
const outPath = resolve(here, "../../test/data/input-golden.tsv");

const args = new Set(process.argv.slice(2));
const update = args.has("--update");
const only = [...args]
	.find((a) => a.startsWith("--only="))
	?.slice("--only=".length);

const MOD = { alt: 1, ctrl: 2, meta: 4, shift: 8 };

const KEYS = {
	ArrowLeft: [37, "ArrowLeft", "ArrowLeft"],
	ArrowUp: [38, "ArrowUp", "ArrowUp"],
	ArrowRight: [39, "ArrowRight", "ArrowRight"],
	ArrowDown: [40, "ArrowDown", "ArrowDown"],
	PageUp: [33, "PageUp", "PageUp"],
	PageDown: [34, "PageDown", "PageDown"],
	Home: [36, "Home", "Home"],
	End: [35, "End", "End"],
	Backspace: [8, "Backspace", "Backspace"],
	Delete: [46, "Delete", "Delete"],
	Insert: [45, "Insert", "Insert"],
	Enter: [13, "Enter", "Enter"],
	Tab: [9, "Tab", "Tab"],
	Escape: [27, "Escape", "Escape"],
	Space: [32, " ", "Space"],
};

for (const letter of "ABCDEFGHIJKLMNOPQRSTUVWXYZ") {
	KEYS[letter] = [letter.charCodeAt(0), letter.toLowerCase(), "Key" + letter];
}

function findChrome() {
	if (process.env.MC_CHROME) {
		return process.env.MC_CHROME;
	}
	const home = process.env.HOME ?? "";
	const root = `${home}/.cache/puppeteer/chrome-headless-shell`;
	if (existsSync(root)) {
		for (const dir of readdirSync(root).sort().reverse()) {
			const exe = join(
				root,
				dir,
				"chrome-headless-shell-linux64",
				"chrome-headless-shell",
			);
			if (existsSync(exe)) {
				return exe;
			}
		}
	}
	throw new Error(
		"no headless chrome found; run: `npx puppeteer browsers install chrome-headless-shell`",
	);
}

const escape = (value) =>
	String(value)
		.replaceAll("\\", "\\\\")
		.replaceAll("\t", "\\t")
		.replaceAll("\n", "\\n")
		.replaceAll("\r", "\\r");

const quote = (value) => '"' + escape(value) + '"';

async function main() {
	const server = createServer((req, res) => {
		res.writeHead(200, { "content-type": "text/html; charset=utf-8" });
		res.end(PAGE);
	});
	await new Promise((done) => server.listen(0, "127.0.0.1", done));
	const origin = `http://127.0.0.1:${server.address().port}`;

	const browser = await puppeteer.launch({
		executablePath: findChrome(),
		args: [
			"--no-sandbox",
			"--disable-gpu",
			"--force-device-scale-factor=1",
		],
	});
	const page = await browser.newPage();
	await page.goto(origin, { waitUntil: "load" });
	await page.bringToFront();
	await browser
		.defaultBrowserContext()
		.overridePermissions(origin, ["clipboard-read", "clipboard-write"]);

	const browserCdp = await browser.target().createCDPSession();
	await browserCdp.send("Browser.grantPermissions", {
		origin,
		permissions: ["clipboardReadWrite", "clipboardSanitizedWrite"],
	});

	const cdp = await page.createCDPSession();
	const rows = [];
	let chromeVersion = await browser.version();

	const selected = cases.filter((c) => !only || c.name.startsWith(only));
	if (selected.length === 0) {
		throw new Error(`no case matches --only=${only}`);
	}

	for (const testCase of selected) {
		const field = testCase.field ?? {};
		rows.push([
			'#field',
			testCase.name,
			`tag=${field.tag === 'textarea' ? 'textarea' : 'input'}`,
			`type=${field.type ?? 'text'}`,
			`maxlength=${field.maxlength ?? -1}`,
			`readonly=${field.readonly ? 1 : 0}`,
			`disabled=${field.disabled ? 1 : 0}`,
			'',
			'',
		]);
		await page.evaluate(
			(cfg) => window.__parity.setup(cfg),
			field,
		);

		let stepIndex = 0;
		for (const step of testCase.steps) {
			const label = await applyStep(page, cdp, step);
			const state = await page.evaluate(() => window.__parity.state());

			rows.push([
				testCase.name,
				String(stepIndex++),
				label.action,
				label.payload,
				quote(state.value),
				`${state.selStart},${state.selEnd}`,
				state.dir,
				state.focused ? "1" : "0",
				state.events.length === 0 ? "-" : state.events.join(","),
			]);
		}
	}

	await browser.close();
	server.close();

	const header = [
		"# " + chromeVersion,
		"# auto generated - do not edit",
		"# columns: case  step  action  payload  value  sel(graphemes)  dir  focus  events",
	].join("\n");
	const body = rows.map((r) => r.join("\t")).join("\n");
	const text = `${header}\n${body}\n`;

	if (!update) {
		if (!existsSync(outPath)) {
			console.error(
				`missing golden table at ${outPath}; run with --update`,
			);
			process.exit(2);
		}
		const existing = readFileSync(outPath, "utf8");
		if (existing !== text) {
			console.error("golden table differs from Chrome. diff:");
			console.error(await diffText(existing, text));
			process.exit(1);
		}
		console.log(`ok: ${rows.length} steps match ${outPath}`);
		return;
	}

	mkdirSync(dirname(outPath), { recursive: true });
	writeFileSync(outPath, text);
	console.log(
		`wrote ${rows.length} steps in ${selected.length} cases to ${outPath}`,
	);
	console.log(`chrome: ${chromeVersion}`);
}

async function diffText(a, b) {
	const { spawnSync } = await import("node:child_process");
	const tmpA = resolve(here, ".golden.a");
	const tmpB = resolve(here, ".golden.b");
	writeFileSync(tmpA, a);
	writeFileSync(tmpB, b);
	const out = spawnSync("diff", ["-u", tmpA, tmpB], {
		encoding: "utf8",
	}).stdout;
	const { unlinkSync } = await import("node:fs");
	unlinkSync(tmpA);
	unlinkSync(tmpB);
	return out;
}

async function applyStep(page, cdp, step) {
	if (step.focus) {
		await page.evaluate(() => window.__parityField.focus());
		return { action: "focus", payload: "" };
	}
	if (step.blur) {
		await page.evaluate(() => window.__parityField.blur());
		return { action: "blur", payload: "" };
	}
	if (step.tab) {
		await page.evaluate(() => {
			document.body.tabIndex = -1;
			document.body.focus();
		});
		return { action: "focusBody", payload: "" };
	}
	if (step.sel) {
		await page.evaluate((range) => {
			const el = window.__parityField;
			const bounds = [
				...new Intl.Segmenter("en", {
					granularity: "grapheme",
				}).segment(el.value),
			].map((x) => x.index);
			const at = (i) =>
				i >= bounds.length ? el.value.length : bounds[i];
			el.setSelectionRange(
				at(range[0]),
				at(range[1]),
				range[1] < range[0] ? "backward" : "forward",
			);
		}, step.sel);
		return { action: "select", payload: `${step.sel[0]},${step.sel[1]}` };
	}
	if (step.text !== undefined) {
		await cdp.send("Input.insertText", { text: step.text });
		return { action: "text", payload: quote(step.text) };
	}
	if (step.type !== undefined) {
		for (const ch of step.type) {
			await cdp.send("Input.dispatchKeyEvent", {
				type: "keyDown",
				key: ch,
				text: ch,
				unmodifiedText: ch,
			});
			await cdp.send("Input.dispatchKeyEvent", {
				type: "keyUp",
				key: ch,
			});
		}
		return { action: "type", payload: quote(step.type) };
	}
	if (step.key) {
		await pressKey(cdp, step.key, step.mods ?? []);
		return {
			action: "key",
			payload: step.mods?.length
				? `${step.key}@${step.mods.join("+")}`
				: step.key,
		};
	}
	if (step.click) {
		const point = await page.evaluate(
			(at) => window.__parity.caretPoint(at),
			step.click.at,
		);
		await clickAt(
			cdp,
			point.x - 1,
			point.y,
			step.click.count ?? 1,
			step.click.shift ? MOD.shift : 0,
		);
		return {
			action: "click",
			payload: `${step.click.at}${step.click.count > 1 ? "x" + step.click.count : ""}${
				step.click.shift ? "@shift" : ""
			}`,
		};
	}
	if (step.clickFar) {
		const rect = await page.evaluate(() => window.__parity.fieldRect());
		await clickAt(cdp, rect.x + rect.w - 12, rect.y + rect.h / 2, 1, 0);
		return { action: "clickFar", payload: "" };
	}
	if (step.drag) {
		const from = await page.evaluate(
			(at) => window.__parity.caretPoint(at),
			step.drag.from,
		);
		const to = await page.evaluate(
			(at) => window.__parity.caretPoint(at),
			step.drag.to,
		);
		await dragTo(
			cdp,
			{ x: from.x - 1, y: from.y },
			{ x: to.x - 1, y: to.y },
		);
		return {
			action: "drag",
			payload: `${step.drag.from}->${step.drag.to}`,
		};
	}
	if (step.compose !== undefined) {
		await cdp.send("Input.imeSetComposition", {
			text: step.compose,
			selectionStart: step.compose.length,
			selectionEnd: step.compose.length,
		});
		return { action: "compose", payload: quote(step.compose) };
	}
	if (step.commit !== undefined) {
		await cdp.send("Input.insertText", { text: step.commit });
		return { action: "commit", payload: quote(step.commit) };
	}
	if (step.clipboard !== undefined) {
		await page.evaluate(
			(text) => navigator.clipboard.writeText(text),
			step.clipboard,
		);
		return { action: "setClipboard", payload: quote(step.clipboard) };
	}
	if (step.veto !== undefined) {
		await page.evaluate((list) => window.__parity.setVeto(list), step.veto);
		return {
			action: "veto",
			payload: step.veto.length ? step.veto.join("+") : "none",
		};
	}
	throw new Error(`unknown step: ${JSON.stringify(step)}`);
}

async function pressKey(cdp, name, mods) {
	const info = KEYS[name.length === 1 ? name.toUpperCase() : name];
	if (!info) {
		throw new Error(`unknown key: ${name}`);
	}
	const [vk, key, code] = info;
	const modifiers = mods.reduce((mask, m) => mask | MOD[m], 0);
	const base = {
		key,
		code,
		windowsVirtualKeyCode: vk,
		nativeVirtualKeyCode: vk,
		modifiers,
	};
	await cdp.send("Input.dispatchKeyEvent", { ...base, type: "rawKeyDown" });
	await cdp.send("Input.dispatchKeyEvent", { ...base, type: "keyUp" });
}

async function clickAt(cdp, x, y, count, modifiers) {
	for (let i = 1; i <= count; i++) {
		await cdp.send("Input.dispatchMouseEvent", {
			type: "mousePressed",
			x,
			y,
			button: "left",
			buttons: 1,
			clickCount: i,
			modifiers,
		});
		await cdp.send("Input.dispatchMouseEvent", {
			type: "mouseReleased",
			x,
			y,
			button: "left",
			buttons: 0,
			clickCount: i,
			modifiers,
		});
	}
}

async function dragTo(cdp, from, to) {
	const send = (type, x, y, extra) =>
		cdp.send("Input.dispatchMouseEvent", {
			type,
			x,
			y,
			button: "left",
			clickCount: 1,
			...extra,
		});

	await send("mouseMoved", from.x, from.y, { buttons: 0 });
	await send("mousePressed", from.x, from.y, { buttons: 1 });
	for (let i = 1; i <= 6; i++) {
		const t = i / 6;
		await send(
			"mouseMoved",
			from.x + (to.x - from.x) * t,
			from.y + (to.y - from.y) * t,
			{
				buttons: 1,
				clickCount: 0,
			},
		);
		await new Promise((done) => setTimeout(done, 8));
	}
	await send("mouseReleased", to.x, to.y, { buttons: 0 });
}

main().catch((error) => {
	console.error(error.stack ?? error);
	process.exit(2);
});
