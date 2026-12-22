# running

```sh
npm install
npx puppeteer browsers install chrome-headless-shell
node run.mjs --update
node run.mjs # verify repo == chrome
node run.mjs --only=undo
```

`MC_CHROME=/path/to/chrome-headless-shell` overrides binary.
