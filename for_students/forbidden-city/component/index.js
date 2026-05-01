// @ts-check
//
// Forbidden City — Component Barrel
// =================================
//
// Single import root for the main scene file (07-06-01.js).  Each
// component module is fully self-contained and re-exports cleanly
// through here so the scene file never has to know which class lives
// where.
//
//   - utils.js        shared materials, geometry, math helpers
//   - creatures.js    Dragon, Phoenix, butterflies, palace animals, fish
//   - buildings.js    palace, ground, walls, towers, pagoda, temple
//   - environment.js  moat, sky, mountain ring, drifting clouds
//   - people.js       crowd, guards, study room, working yards, procession
//   - decorations.js  lanterns, props, plaques, banners, trees, plantings

export * from "./utils.js";
export * from "./creatures.js";
export * from "./buildings.js";
export * from "./environment.js";
export * from "./people.js";
export * from "./decorations.js";
