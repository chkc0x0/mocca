# TODO

## Content

- [ ] add font fallback outside the font stack (registered fonts and FontProvider)
- [ ] optimize text (i feel like its slow)
- [ ] docs lol
- [ ] css text properties
- [ ] tab width prop
- [ ] better platform specific to linux/wayland
- [ ] enhance texture api part 2 (dirty rects and other stuff)
- [ ] freetype module (should i though?)
- [ ] make color space a choice in anim (currently only oklab)
- [ ] flip for properties without anim
- [ ] widgets
- [ ] scroll area: wheel over scrollbar
- [ ] scroll area: stick to end, edge fades, corner, controller
- [ ] scroll area: only make the viewport a tab stop when it overflows
- [ ] split the scroll area primitive so scrolling does not rerender the content
- [ ] leaving scroll area here to focus on other stuff
- [ ] error boundaries
- [ ] rt

## Done

- [x] skia backend
- [x] selectors
- [x] decouple platform and renderer
- [x] added PlatformInterface to make platform surface creation (and platform in general) not so awkward
- [x] add texture support (freetype kinda depends on this)
- [x] enhance texture api part 1 (`BackgroundImage("cat.png")`)
- [x] sparse event storage
- [x] make transitions per property instead of "global"
- [x] fade colors through alpha instead of oklab when an endpoint is transparent
- [x] refactor Node::Paint
- [x] refactor drawing api
- [x] dedupe styles in node (per category later)
- [x] a11y: aria struct
- [x] a11y: [accesskit](https://github.com/AccessKit/accesskit-c)
- [x] a11y: kbd nav
