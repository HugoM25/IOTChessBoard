#pragma once

const char WEB_PAGE[] = R"HTML(<!DOCTYPE html>
<html lang="en">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<meta name="theme-color" content="#1d2321">
<title>Chessboard</title>
<link rel="icon" href="data:,">
<style>
  * { box-sizing: border-box; }
  [hidden] { display: none !important; }
  body { margin: 0 auto; padding: 16px; max-width: 520px; background: #1d2321; color: #eef0ea;
         font: 16px/1.4 system-ui, sans-serif; }
  button { font: inherit; color: inherit; cursor: pointer; }
  button:active { opacity: .7; }
  button:disabled { opacity: .4; }
  :focus-visible { outline: 3px solid #8fce9b; outline-offset: 2px; }
  header { display: flex; justify-content: space-between; align-items: baseline; margin-bottom: 12px; }
  h1 { font-size: 20px; margin: 0; }
  #status { font-size: 14px; color: #f0b35a; }
  #status.ok { color: #8fce9b; }

  #modes { display: grid; grid-template-columns: repeat(5, 1fr); margin-bottom: 12px;
           background: #2a322e; border-radius: 10px; padding: 4px; }
  #modes button { height: 40px; padding: 0; border: 0; border-radius: 7px; background: none; font-size: 13px; }
  #modes [aria-pressed=true] { background: #eef0ea; color: #1d2321; font-weight: 600; }

  #board { display: grid; grid-template: repeat(8, minmax(0, 1fr)) / repeat(8, minmax(0, 1fr)); aspect-ratio: 1;
           user-select: none; -webkit-user-select: none; }
  #board.paint { touch-action: none; cursor: pointer; }
  .sq { position: relative; display: grid; place-items: center; background: #6f8f72; min-width: 0; }
  .sq.light { background: #dfe3d0; }
  .sq.lit { box-shadow: inset 0 0 0 5px var(--led), inset 0 0 0 6px #0008; }
  .sq.piece::after { content: ""; position: absolute; top: 18%; width: 42%; height: 42%; border-radius: 50%;
                     background: #23302a; border: 2px solid #fff; }
  .man { position: absolute; inset: 7px; background: center / contain no-repeat; }
  .man.away { opacity: .35; }
  .sq span { position: absolute; left: 7px; bottom: 6px; font-size: 9px; line-height: 1; color: #1d2321; }

  #info { min-height: 44px; margin: 12px 0; font-size: 15px; }
  #board.play ~ #info { min-height: 0; font-size: 17px; }
  #without { margin: -8px 0 12px; font-size: 14px; color: #b4bdb6; }
  #start { width: 100%; height: 48px; margin-bottom: 8px; border: 0; border-radius: 8px;
           background: #eef0ea; color: #1d2321; font-weight: 600; }
  #moves { max-height: 96px; overflow-y: auto; margin-bottom: 12px; font-size: 15px; line-height: 1.6;
           color: #b4bdb6; font-variant-numeric: tabular-nums; }
  #moves:empty { display: none; }
  #colors { display: grid; grid-template-columns: repeat(8, 1fr); gap: 8px; margin-bottom: 16px; }
  #colors button, #colors input { width: 100%; height: 44px; padding: 0; border: 2px solid #55605a;
                                  border-radius: 8px; background: none; }
  #colors .on { outline: 3px solid #fff; outline-offset: 1px; }
  .row { display: grid; grid-auto-flow: column; grid-auto-columns: 1fr; gap: 8px; margin-bottom: 8px; }
  .row button, #nano { height: 48px; border: 0; border-radius: 8px; background: #38433d; }
  label { display: grid; grid-template-columns: auto 1fr 3em; align-items: center; gap: 12px; height: 48px; }
  label output { text-align: right; }
  #brightness { width: 100%; height: 32px; margin: 0; accent-color: #8fce9b; }
  details { margin-top: 8px; border-top: 1px solid #38433d; font-size: 14px; color: #b4bdb6; }
  summary { padding: 14px 0; cursor: pointer; }
  details p { margin: 0 0 12px; }
  #nano { width: 100%; color: #eef0ea; }
</style>
</head>
<body>
<header><h1>Chessboard</h1><span id="status" role="status">Connecting…</span></header>
<div id="modes"></div>
<div id="board"></div>
<div id="info"></div>
<div id="without"></div>
<button id="start">Start without them</button>
<div id="promotion" class="row"></div>
<div id="moves"></div>
<div id="colors"></div>
<div class="row">
  <button id="fill">Light all</button>
  <button id="clear">All off</button>
  <button id="undo">Undo</button>
  <button id="new">New game</button>
  <button id="flip">Flip board</button>
</div>
<label>Brightness <input id="brightness" type="range" min="5" max="100" step="5"><output id="percent"></output></label>
<details id="update">
  <summary>Update the Arduino Nano</summary>
  <p>Frees the Nano's serial line for 5 minutes, so a computer can upload to it over USB.</p>
  <button id="nano">Free the line</button>
</details>
<script>
const $ = id => document.getElementById(id);
const OFF = '000000';
const COLORS = { Red: 'ff0000', Orange: 'ff6000', Yellow: 'ffff00', Green: '00ff00',
                 Cyan: '00ffff', Blue: '0000ff', White: 'ffffff' };
const MODES = { play: 'Play', paint: 'Paint', pieces: 'Pieces', moves: 'Last move', start: 'Setup' };
const PIECES = {
  P: "<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 45 45'><path d='m 22.5,9 c -2.21,0 -4,1.79 -4,4 0,0.89 0.29,1.71 0.78,2.38 C 17.33,16.5 16,18.59 16,21 c 0,2.03 0.94,3.84 2.41,5.03 C 15.41,27.09 11,31.58 11,39.5 H 34 C 34,31.58 29.59,27.09 26.59,26.03 28.06,24.84 29,23.03 29,21 29,18.59 27.67,16.5 25.72,15.38 26.21,14.71 26.5,13.89 26.5,13 c 0,-2.21 -1.79,-4 -4,-4 z' style='fill:#ffffff;fill-rule:nonzero;stroke:#000000;stroke-width:1.5;stroke-linecap:round;stroke-linejoin:miter;'/></svg>",
  N: "<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 45 45'><g style='fill:none;fill-rule:evenodd;stroke:#000000;stroke-width:1.5;stroke-linecap:round;stroke-linejoin:round;' transform='translate(0,0.3)'><path d='M 22,10 C 32.5,11 38.5,18 38,39 L 15,39 C 15,30 25,32.5 23,18' style='fill:#ffffff;stroke:#000000;' /><path d='M 24,18 C 24.38,20.91 18.45,25.37 16,27 C 13,29 13.18,31.34 11,31 C 9.958,30.06 12.41,27.96 11,28 C 10,28 11.19,29.23 10,30 C 9,30 5.997,31 6,26 C 6,24 12,14 12,14 C 12,14 13.89,12.1 14,10.5 C 13.27,9.506 13.5,8.5 13.5,7.5 C 14.5,6.5 16.5,10 16.5,10 L 18.5,10 C 18.5,10 19.28,8.008 21,7 C 22,7 22,10 22,10' style='fill:#ffffff;stroke:#000000;' /><path d='M 9.5 25.5 A 0.5 0.5 0 1 1 8.5,25.5 A 0.5 0.5 0 1 1 9.5 25.5 z' style='fill:#000000;stroke:#000000;' /><path d='M 15 15.5 A 0.5 1.5 0 1 1 14,15.5 A 0.5 1.5 0 1 1 15 15.5 z' transform='matrix(0.866,0.5,-0.5,0.866,9.693,-5.173)' style='fill:#000000;stroke:#000000;' /></g></svg>",
  B: "<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 45 45'><g style='fill:none;fill-rule:evenodd;stroke:#000000;stroke-width:1.5;stroke-linecap:round;stroke-linejoin:round;' transform='translate(0,0.6)'><g style='fill:#ffffff;stroke:#000000;stroke-linecap:butt;'><path d='M 9,36 C 12.39,35.03 19.11,36.43 22.5,34 C 25.89,36.43 32.61,35.03 36,36 C 36,36 37.65,36.54 39,38 C 38.32,38.97 37.35,38.99 36,38.5 C 32.61,37.53 25.89,38.96 22.5,37.5 C 19.11,38.96 12.39,37.53 9,38.5 C 7.65,38.99 6.68,38.97 6,38 C 7.35,36.54 9,36 9,36 z'/><path d='M 15,32 C 17.5,34.5 27.5,34.5 30,32 C 30.5,30.5 30,30 30,30 C 30,27.5 27.5,26 27.5,26 C 33,24.5 33.5,14.5 22.5,10.5 C 11.5,14.5 12,24.5 17.5,26 C 17.5,26 15,27.5 15,30 C 15,30 14.5,30.5 15,32 z'/><path d='M 25 8 A 2.5 2.5 0 1 1 20,8 A 2.5 2.5 0 1 1 25 8 z'/></g><path d='M 17.5,26 L 27.5,26 M 15,30 L 30,30 M 22.5,15.5 L 22.5,20.5 M 20,18 L 25,18' style='fill:none;stroke:#000000;stroke-linejoin:miter;'/></g></svg>",
  R: "<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 45 45'><g style='fill:#ffffff;fill-rule:evenodd;stroke:#000000;stroke-width:1.5;stroke-linecap:round;stroke-linejoin:round;' transform='translate(0,0.3)'><path d='M 9,39 L 36,39 L 36,36 L 9,36 L 9,39 z ' style='stroke-linecap:butt;' /><path d='M 12,36 L 12,32 L 33,32 L 33,36 L 12,36 z ' style='stroke-linecap:butt;' /><path d='M 11,14 L 11,9 L 15,9 L 15,11 L 20,11 L 20,9 L 25,9 L 25,11 L 30,11 L 30,9 L 34,9 L 34,14' style='stroke-linecap:butt;' /><path d='M 34,14 L 31,17 L 14,17 L 11,14' /><path d='M 31,17 L 31,29.5 L 14,29.5 L 14,17' style='stroke-linecap:butt;stroke-linejoin:miter;' /><path d='M 31,29.5 L 32.5,32 L 12.5,32 L 14,29.5' /><path d='M 11,14 L 34,14' style='fill:none;stroke:#000000;stroke-linejoin:miter;' /></g></svg>",
  Q: "<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 45 45'><g style='fill:#ffffff;stroke:#000000;stroke-width:1.5;stroke-linejoin:round'><path d='M 9,26 C 17.5,24.5 30,24.5 36,26 L 38.5,13.5 L 31,25 L 30.7,10.9 L 25.5,24.5 L 22.5,10 L 19.5,24.5 L 14.3,10.9 L 14,25 L 6.5,13.5 L 9,26 z'/><path d='M 9,26 C 9,28 10.5,28 11.5,30 C 12.5,31.5 12.5,31 12,33.5 C 10.5,34.5 11,36 11,36 C 9.5,37.5 11,38.5 11,38.5 C 17.5,39.5 27.5,39.5 34,38.5 C 34,38.5 35.5,37.5 34,36 C 34,36 34.5,34.5 33,33.5 C 32.5,31 32.5,31.5 33.5,30 C 34.5,28 36,28 36,26 C 27.5,24.5 17.5,24.5 9,26 z'/><path d='M 11.5,30 C 15,29 30,29 33.5,30' style='fill:none'/><path d='M 12,33.5 C 18,32.5 27,32.5 33,33.5' style='fill:none'/><circle cx='6' cy='12' r='2' /><circle cx='14' cy='9' r='2' /><circle cx='22.5' cy='8' r='2' /><circle cx='31' cy='9' r='2' /><circle cx='39' cy='12' r='2' /></g></svg>",
  K: "<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 45 45'><g fill='none' fill-rule='evenodd' stroke='#000' stroke-linecap='round' stroke-linejoin='round' stroke-width='1.5'><path stroke-linejoin='miter' d='M22.5 11.63V6M20 8h5'/><path fill='#fff' stroke-linecap='butt' stroke-linejoin='miter' d='M22.5 25s4.5-7.5 3-10.5c0 0-1-2.5-3-2.5s-3 2.5-3 2.5c-1.5 3 3 10.5 3 10.5'/><path fill='#fff' d='M12.5 37c5.5 3.5 14.5 3.5 20 0v-7s9-4.5 6-10.5c-4-6.5-13.5-3.5-16 4V27v-3.5c-2.5-7.5-12-10.5-16-4-3 6 6 10.5 6 10.5v7'/><path d='M12.5 30c5.5-3 14.5-3 20 0m-20 3.5c5.5-3 14.5-3 20 0m-20 3.5c5.5-3 14.5-3 20 0'/></g></svg>",
  p: "<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 45 45'><path d='m 22.5,9 c -2.21,0 -4,1.79 -4,4 0,0.89 0.29,1.71 0.78,2.38 C 17.33,16.5 16,18.59 16,21 c 0,2.03 0.94,3.84 2.41,5.03 C 15.41,27.09 11,31.58 11,39.5 H 34 C 34,31.58 29.59,27.09 26.59,26.03 28.06,24.84 29,23.03 29,21 29,18.59 27.67,16.5 25.72,15.38 26.21,14.71 26.5,13.89 26.5,13 c 0,-2.21 -1.79,-4 -4,-4 z' style='fill:#000000;fill-rule:nonzero;stroke:#000000;stroke-width:1.5;stroke-linecap:round;stroke-linejoin:miter;'/></svg>",
  n: "<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 45 45'><g style='fill:none;fill-rule:evenodd;stroke:#000000;stroke-width:1.5;stroke-linecap:round;stroke-linejoin:round;' transform='translate(0,0.3)'><path d='M 22,10 C 32.5,11 38.5,18 38,39 L 15,39 C 15,30 25,32.5 23,18' style='fill:#000000;stroke:#000000;' /><path d='M 24,18 C 24.38,20.91 18.45,25.37 16,27 C 13,29 13.18,31.34 11,31 C 9.958,30.06 12.41,27.96 11,28 C 10,28 11.19,29.23 10,30 C 9,30 5.997,31 6,26 C 6,24 12,14 12,14 C 12,14 13.89,12.1 14,10.5 C 13.27,9.506 13.5,8.5 13.5,7.5 C 14.5,6.5 16.5,10 16.5,10 L 18.5,10 C 18.5,10 19.28,8.008 21,7 C 22,7 22,10 22,10' style='fill:#000000;stroke:#000000;' /><path d='M 9.5 25.5 A 0.5 0.5 0 1 1 8.5,25.5 A 0.5 0.5 0 1 1 9.5 25.5 z' style='fill:#ffffff;stroke:#ffffff;' /><path d='M 15 15.5 A 0.5 1.5 0 1 1 14,15.5 A 0.5 1.5 0 1 1 15 15.5 z' transform='matrix(0.866,0.5,-0.5,0.866,9.693,-5.173)' style='fill:#ffffff;stroke:#ffffff;' /><path d='M 24.55,10.4 L 24.1,11.85 L 24.6,12 C 27.75,13 30.25,14.49 32.5,18.75 C 34.75,23.01 35.75,29.06 35.25,39 L 35.2,39.5 L 37.45,39.5 L 37.5,39 C 38,28.94 36.62,22.15 34.25,17.66 C 31.88,13.17 28.46,11.02 25.06,10.5 L 24.55,10.4 z ' style='fill:#ffffff;stroke:none;' /></g></svg>",
  b: "<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 45 45'><g style='fill:none;fill-rule:evenodd;stroke:#000000;stroke-width:1.5;stroke-linecap:round;stroke-linejoin:round;' transform='translate(0,0.6)'><g style='fill:#000000;stroke:#000000;stroke-linecap:butt;'><path d='M 9,36 C 12.39,35.03 19.11,36.43 22.5,34 C 25.89,36.43 32.61,35.03 36,36 C 36,36 37.65,36.54 39,38 C 38.32,38.97 37.35,38.99 36,38.5 C 32.61,37.53 25.89,38.96 22.5,37.5 C 19.11,38.96 12.39,37.53 9,38.5 C 7.65,38.99 6.68,38.97 6,38 C 7.35,36.54 9,36 9,36 z'/><path d='M 15,32 C 17.5,34.5 27.5,34.5 30,32 C 30.5,30.5 30,30 30,30 C 30,27.5 27.5,26 27.5,26 C 33,24.5 33.5,14.5 22.5,10.5 C 11.5,14.5 12,24.5 17.5,26 C 17.5,26 15,27.5 15,30 C 15,30 14.5,30.5 15,32 z'/><path d='M 25 8 A 2.5 2.5 0 1 1 20,8 A 2.5 2.5 0 1 1 25 8 z'/></g><path d='M 17.5,26 L 27.5,26 M 15,30 L 30,30 M 22.5,15.5 L 22.5,20.5 M 20,18 L 25,18' style='fill:none;stroke:#ffffff;stroke-linejoin:miter;'/></g></svg>",
  r: "<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 45 45'><g style='fill:#000000;fill-rule:evenodd;stroke:#000000;stroke-width:1.5;stroke-linecap:round;stroke-linejoin:round;' transform='translate(0,0.3)'><path d='M 9,39 L 36,39 L 36,36 L 9,36 L 9,39 z ' style='stroke-linecap:butt;' /><path d='M 12.5,32 L 14,29.5 L 31,29.5 L 32.5,32 L 12.5,32 z ' style='stroke-linecap:butt;' /><path d='M 12,36 L 12,32 L 33,32 L 33,36 L 12,36 z ' style='stroke-linecap:butt;' /><path d='M 14,29.5 L 14,16.5 L 31,16.5 L 31,29.5 L 14,29.5 z ' style='stroke-linecap:butt;stroke-linejoin:miter;' /><path d='M 14,16.5 L 11,14 L 34,14 L 31,16.5 L 14,16.5 z ' style='stroke-linecap:butt;' /><path d='M 11,14 L 11,9 L 15,9 L 15,11 L 20,11 L 20,9 L 25,9 L 25,11 L 30,11 L 30,9 L 34,9 L 34,14 L 11,14 z ' style='stroke-linecap:butt;' /><path d='M 12,35.5 L 33,35.5 L 33,35.5' style='fill:none;stroke:#ffffff;stroke-width:1;stroke-linejoin:miter;' /><path d='M 13,31.5 L 32,31.5' style='fill:none;stroke:#ffffff;stroke-width:1;stroke-linejoin:miter;' /><path d='M 14,29.5 L 31,29.5' style='fill:none;stroke:#ffffff;stroke-width:1;stroke-linejoin:miter;' /><path d='M 14,16.5 L 31,16.5' style='fill:none;stroke:#ffffff;stroke-width:1;stroke-linejoin:miter;' /><path d='M 11,14 L 34,14' style='fill:none;stroke:#ffffff;stroke-width:1;stroke-linejoin:miter;' /></g></svg>",
  q: "<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 45 45'><g style='fill:#000000;stroke:#000000;stroke-width:1.5;stroke-linecap:round;stroke-linejoin:round'><path d='M 9,26 C 17.5,24.5 30,24.5 36,26 L 38.5,13.5 L 31,25 L 30.7,10.9 L 25.5,24.5 L 22.5,10 L 19.5,24.5 L 14.3,10.9 L 14,25 L 6.5,13.5 L 9,26 z' style='stroke-linecap:butt;fill:#000000' /><path d='m 9,26 c 0,2 1.5,2 2.5,4 1,1.5 1,1 0.5,3.5 -1.5,1 -1,2.5 -1,2.5 -1.5,1.5 0,2.5 0,2.5 6.5,1 16.5,1 23,0 0,0 1.5,-1 0,-2.5 0,0 0.5,-1.5 -1,-2.5 -0.5,-2.5 -0.5,-2 0.5,-3.5 1,-2 2.5,-2 2.5,-4 -8.5,-1.5 -18.5,-1.5 -27,0 z' /><path d='M 11.5,30 C 15,29 30,29 33.5,30' /><path d='m 12,33.5 c 6,-1 15,-1 21,0' /><circle cx='6' cy='12' r='2' /><circle cx='14' cy='9' r='2' /><circle cx='22.5' cy='8' r='2' /><circle cx='31' cy='9' r='2' /><circle cx='39' cy='12' r='2' /><path d='M 11,38.5 A 35,35 1 0 0 34,38.5' style='fill:none;stroke:#000000;stroke-linecap:butt;' /><g style='fill:none;stroke:#ffffff;'><path d='M 11,29 A 35,35 1 0 1 34,29' /><path d='M 12.5,31.5 L 32.5,31.5' /><path d='M 11.5,34.5 A 35,35 1 0 0 33.5,34.5' /><path d='M 10.5,37.5 A 35,35 1 0 0 34.5,37.5' /></g></g></svg>",
  k: "<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 45 45'><g style='fill:none;fill-rule:evenodd;stroke:#000000;stroke-width:1.5;stroke-linecap:round;stroke-linejoin:round;'><path d='M 22.5,11.63 L 22.5,6' style='fill:none;stroke:#000000;stroke-linejoin:miter;' id='path6570'/><path d='M 22.5,25 C 22.5,25 27,17.5 25.5,14.5 C 25.5,14.5 24.5,12 22.5,12 C 20.5,12 19.5,14.5 19.5,14.5 C 18,17.5 22.5,25 22.5,25' style='fill:#000000;stroke-linecap:butt;stroke-linejoin:miter;'/><path d='M 12.5,37 C 18,40.5 27,40.5 32.5,37 L 32.5,30 C 32.5,30 41.5,25.5 38.5,19.5 C 34.5,13 25,16 22.5,23.5 L 22.5,27 L 22.5,23.5 C 20,16 10.5,13 6.5,19.5 C 3.5,25.5 12.5,30 12.5,30 L 12.5,37' style='fill:#000000;stroke:#000000;'/><path d='M 20,8 L 25,8' style='fill:none;stroke:#000000;stroke-linejoin:miter;'/><path d='M 32,29.5 C 32,29.5 40.5,25.5 38.03,19.85 C 34.15,14 25,18 22.5,24.5 L 22.5,26.6 L 22.5,24.5 C 20,18 10.85,14 6.97,19.85 C 4.5,25.5 13,29.5 13,29.5' style='fill:none;stroke:#ffffff;'/><path d='M 12.5,30 C 18,27 27,27 32.5,30 M 12.5,33.5 C 18,30.5 27,30.5 32.5,33.5 M 12.5,37 C 18,34 27,34 32.5,37' style='fill:none;stroke:#ffffff;'/></g></svg>",
};
const PROMOTIONS = { q: 'Queen', r: 'Rook', b: 'Bishop', n: 'Knight' };
let mode = 'paint', color = COLORS.Green, brightness = 100;
let flipped = localStorage.getItem('flipped') === '1';
let pieces = '0'.repeat(64), leds = Array(64).fill(OFF);
let online = false;
let brush = null;            // colour being painted during a drag
let lastX = 0, lastY = 0;
let queue = new Map();       // painted square -> colour, waiting to be sent
let settingsChanged = false; // mode, colour or brightness waiting to be sent
let sending = false, edits = 0;
let game = { board: '.'.repeat(64), phase: 0, white: 1, plies: 0, without: '' };
let movesOf = '';            // which version of the game the list of moves shows
let newGameAsked = 0;        // when New game was tapped once
let released = 0;            // seconds left with the Nano's line cut, 0 when connected

// Square 0 is h1 and 63 is a8.
const name = i => 'hgfedcba'[i % 8] + (Math.floor(i / 8) + 1);
const squares = [...Array(64).keys()];
const count = (n, word) => `${n} ${word}${n === 1 ? '' : 's'}`;

// "Qpp" becomes "white queen, 2 black pawns"
function pieceList(letters) {
  const names = { k: 'king', q: 'queen', r: 'rook', b: 'bishop', n: 'knight', p: 'pawn' };
  return [...'KQRBNPkqrbnp'].map(c => [c, letters.split(c).length - 1]).filter(([, n]) => n)
    .map(([c, n]) => (n > 1 ? n + ' ' : '') + (c < 'a' ? 'white ' : 'black ') +
                     names[c.toLowerCase()] + (n > 1 ? 's' : '')).join(', ');
}

function setupInfo() {
  const n = game.without.length;
  const extra = squares.some(i => i >= 16 && i < 48 && pieces[i] === '1');
  if (!n || n === 32) return 'Set up the starting position to begin.';
  const text = n === 1 ? '1 piece is missing' : n + ' pieces are missing';
  if (game.canStart) return text + '. Add the rest, or start without.';
  if (extra) return text + '. Clear the red squares first.';
  if (/k/i.test(game.without)) return text + '. Both kings are needed to play.';
  return text + '. There are too few to play.';
}

function gameInfo() {
  const side = game.white ? 'White' : 'Black', other = game.white ? 'Black' : 'White';
  return [
    setupInfo(),
    game.wrong ? 'The board does not match the game. Fill the orange squares and clear the red ones.' :
      side + (game.check ? ' is in check.' : ' to move.') +
      (game.plies ? '' : ' Lift a piece to see where it can go.'),
    `Checkmate. ${other} wins.`,
    `Draw by stalemate. ${side} has no legal move.`,
    'Draw. Neither side has enough pieces to win.',
    'Draw. 75 moves without a capture or a pawn move.',
    'The game has reached the 300 move limit.',
  ][game.phase];
}

function info() {
  if (mode === 'paint')
    return 'Tap or drag across squares to light them. Tap again with the same colour to turn one off.';
  if (!online) return 'Waiting for the board.';
  if (mode === 'play') return gameInfo();
  if (mode === 'pieces')
    return `${count(squares.filter(i => pieces[i] === '1').length, 'piece')} on the board, each lit from below.`;
  if (mode === 'moves') {
    const lit = squares.filter(i => leds[i] !== OFF);
    const to = lit.filter(i => leds[i] === color).map(name).join(', ');
    const from = lit.filter(i => leds[i] !== color).map(name).join(', ');
    if (!lit.length) return 'Move a piece to see where it came from and where it went.';
    return !to ? `Lifted from ${from}.` : !from ? `Placed on ${to}.` : `${from} to ${to}`;
  }
  const isStart = i => i < 16 || i >= 48;
  const missing = squares.filter(i => isStart(i) && pieces[i] === '0').length;
  const extra = squares.filter(i => !isStart(i) && pieces[i] === '1').length;
  if (!missing && !extra) return 'All 32 pieces are in place. Ready to play.';
  return [missing && `${count(missing, 'empty square')} to fill (orange)`,
          extra && `${count(extra, 'piece')} to move away (red)`].filter(Boolean).join(', ') + '.';
}

function draw() {
  [...$('board').children].forEach((el, pos) => {
    const i = flipped ? pos : 63 - pos;
    el.dataset.i = i;
    const lit = leds[i] !== OFF;
    const man = mode === 'play' ? PIECES[game.board[i]] : undefined;
    const piece = pieces[i] === '1' && !man;
    el.className = 'sq' + ((i % 8 + Math.floor(i / 8)) % 2 ? '' : ' light') +
                   (lit ? ' lit' : '') + (piece ? ' piece' : '');
    el.style.setProperty('--led', '#' + leds[i]);
    el.firstChild.textContent = man ? '' : name(i);
    // Faded: the game has a piece here, but the real one is not on its square.
    el.lastChild.className = 'man' + (pieces[i] === '1' ? '' : ' away');
    if (el.man !== man) {
      el.man = man;
      el.lastChild.style.backgroundImage = man ? `url("data:image/svg+xml,${encodeURIComponent(man)}")` : '';
    }
  });
  $('board').className = mode;
  $('info').textContent = info();
  for (const b of $('modes').children) b.ariaPressed = b.dataset.mode === mode;
  $('colors').hidden = mode === 'start' || mode === 'play';
  $('moves').hidden = $('undo').hidden = $('new').hidden = mode !== 'play';
  $('undo').disabled = !game.plies;
  const missing = game.without.length;
  $('start').hidden = mode !== 'play' || !online || !game.canStart || !missing;
  $('start').textContent = missing === 1 ? 'Start without it' : 'Start without them';
  $('without').hidden = mode !== 'play' || !online || !missing || missing === 32;
  $('without').textContent = (game.phase ? 'Playing without: ' : 'Missing: ') + pieceList(game.without);
  $('promotion').hidden = mode !== 'play' || !game.promoted;
  $('new').textContent = Date.now() - newGameAsked < 4000 ? 'Tap to confirm' : 'New game';
  $('fill').hidden = $('clear').hidden = mode !== 'paint';
  const preset = Object.values(COLORS).includes(color);
  for (const b of $('colors').children)
    b.classList.toggle('on', b === custom ? !preset : b.dataset.color === color);
  if (!preset) custom.value = '#' + color;
  $('brightness').value = brightness;
  $('percent').textContent = brightness + '%';
}

function paint(targets, c) {
  for (const i of targets) { leds[i] = c; queue.set(i, c); }
  edits++;
  draw();
  send();
}

function change(settings) {
  ({ mode, color, brightness } = { mode, color, brightness, ...settings });
  settingsChanged = true;
  edits++;
  draw();
  send();
}

async function post(path, body) {
  const r = await fetch(path, { method: 'POST', body, signal: AbortSignal.timeout(3000) });
  if (!r.ok) throw new Error(r.status);
}

async function command(text) {
  try { await post('/api/game', text); } catch { setStatus(false, 'ESP32 unreachable'); }
}

async function loadMoves() {
  const wanted = game.version + '/' + game.plies;
  if (movesOf === wanted) return;
  const r = await fetch('/api/moves', { signal: AbortSignal.timeout(3000) });
  const moves = (await r.text()).split(' ').filter(Boolean);
  $('moves').textContent = moves.map((m, i) => (i % 2 ? '' : i / 2 + 1 + '.\u00a0') + m).join(' ');
  $('moves').scrollTop = $('moves').scrollHeight;
  movesOf = wanted;
}

async function send() {
  if (sending) return;
  sending = true;
  try {
    while (queue.size || settingsChanged) {
      if (settingsChanged) {
        settingsChanged = false;
        await post('/api/settings', `${mode} ${color} ${brightness}`);
        continue;
      }
      const c = queue.values().next().value;
      const mask = squares.map(i => queue.get(i) === c ? '1' : '0').join('');
      for (const [i, v] of [...queue]) if (v === c) queue.delete(i);
      await post('/api/leds', c + mask);
    }
  } catch {
    queue.clear();
    settingsChanged = false;
    setStatus(false, 'ESP32 unreachable');
  }
  edits++;
  sending = false;
}

function setStatus(ok, text) {
  $('status').textContent = text;
  $('status').className = ok ? 'ok' : '';
}

async function refresh() {
  const before = edits;
  try {
    const r = await fetch('/api/state', { signal: AbortSignal.timeout(3000) });
    const s = await r.json();
    ({ pieces, online, released, game } = s);
    // Ignore lights fetched while the user was changing them: they are out of date.
    if (before === edits && !sending) {
      leds = s.leds.match(/.{6}/g);
      ({ mode, color, brightness } = s);
    }
    setStatus(online && !released, released ? 'Ready for Nano upload' :
              online ? 'Connected' : 'Arduino not responding');
    if (released) $('update').open = true;
    $('nano').textContent = released ?
      `Reconnect now (${Math.floor(released / 60)}:${String(released % 60).padStart(2, '0')})` : 'Free the line';
    draw();
    if (mode === 'play') await loadMoves();
  } catch { movesOf = ''; setStatus(false, 'ESP32 unreachable'); }
  setTimeout(refresh, 300);
}

function squareAt(x, y) {
  const el = document.elementFromPoint(x, y)?.closest('.sq');
  return el ? +el.dataset.i : null;
}

for (const _ of squares) {
  const el = document.createElement('div');
  el.append(document.createElement('span'), document.createElement('div'));
  $('board').append(el);
}
$('board').onpointerdown = e => {
  const i = squareAt(e.clientX, e.clientY);
  if (i === null || mode !== 'paint') return;
  [lastX, lastY] = [e.clientX, e.clientY];
  $('board').setPointerCapture(e.pointerId);
  brush = leds[i] === color ? OFF : color;
  paint([i], brush);
};
$('board').onpointermove = e => {
  if (brush === null) return;
  // A fast swipe jumps over squares, so check points all along the way.
  const dx = e.clientX - lastX, dy = e.clientY - lastY;
  const steps = Math.ceil(Math.hypot(dx, dy) / 8);
  const crossed = new Set();
  for (let k = 1; k <= steps; k++) {
    const i = squareAt(lastX + dx * k / steps, lastY + dy * k / steps);
    if (i !== null && leds[i] !== brush) crossed.add(i);
  }
  [lastX, lastY] = [e.clientX, e.clientY];
  if (crossed.size) paint(crossed, brush);
};
$('board').onpointerup = $('board').onpointercancel = () => brush = null;

for (const [id, label] of Object.entries(MODES)) {
  const b = document.createElement('button');
  b.dataset.mode = id;
  b.textContent = label;
  b.onclick = () => change({ mode: id });
  $('modes').append(b);
}
for (const [label, c] of Object.entries(COLORS)) {
  const b = document.createElement('button');
  b.dataset.color = c;
  b.style.background = '#' + c;
  b.ariaLabel = label;
  b.onclick = () => change({ color: c });
  $('colors').append(b);
}
const custom = document.createElement('input');
custom.type = 'color';
custom.value = '#ff00ff';
custom.ariaLabel = 'Custom colour';
custom.onclick = custom.oninput = () => change({ color: custom.value.slice(1) });
$('colors').append(custom);

for (const [piece, label] of Object.entries(PROMOTIONS)) {
  const b = document.createElement('button');
  b.textContent = label;
  b.onclick = () => command(piece);
  $('promotion').append(b);
}
$('start').onclick = () => command('start');
$('undo').onclick = () => command('undo');
$('new').onclick = () => {
  // A game in progress is only dropped on a second tap.
  if (game.phase !== 1 || !game.plies || Date.now() - newGameAsked < 4000) {
    newGameAsked = 0;
    command('new');
  } else {
    newGameAsked = Date.now();
  }
  draw();
};

$('fill').onclick = () => paint(squares, color);
$('clear').onclick = () => paint(squares, OFF);
$('flip').onclick = () => {
  flipped = !flipped;
  localStorage.setItem('flipped', flipped ? '1' : '0');
  draw();
};
$('brightness').oninput = () => change({ brightness: +$('brightness').value });
$('nano').onclick = () => post(released ? '/api/reconnect' : '/api/release')
  .catch(() => setStatus(false, 'ESP32 unreachable'));
draw();
refresh();
</script>
</body>
</html>
)HTML";
