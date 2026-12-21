//
//  Created by ktiays on 2026/11/17.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

/**
 * @fileoverview Closure Compiler externs for the UiUi browser host page contract
 * (Platform/Web/include/UiUiCanvasHost.h) and cross-EM_JS canvas/segmentation bridges.
 * @externs
 */

/** @type {string|undefined} */
var uiuiAppearance;

/** @type {{top: (number|undefined), left: (number|undefined), bottom: (number|undefined), right: (number|undefined)}|undefined} */
var uiuiSafeAreaInsets;

/** @type {number|undefined} */
var uiuiDisplayCornerRadius;

/** @type {function(string): void|undefined} */
var uiuiStatusBarStyle;

/** @type {function(string, boolean): void|undefined} */
var uiuiHostStatus;

/** @type {!Array<!Array<number>>|undefined} */
var uiuiWheelLog;

/** @type {?MediaQueryList|undefined} */
var uiuiDarkSchemeQuery;

/** @type {function(boolean): void|undefined} */
HTMLCanvasElement.prototype.uiuiSetPrefersDrawnPointer;

/** @type {{canvas: !OffscreenCanvas, context: !OffscreenCanvasRenderingContext2D}|undefined} */
var uiuiPathCanvas;

/** @type {{canvas: !OffscreenCanvas, context: !OffscreenCanvasRenderingContext2D}|undefined} */
var galleryCanvas;

/**
 * @type {{
 *   fonts: !Array<string>,
 *   measureContext: ?OffscreenCanvasRenderingContext2D,
 *   measureFont: number,
 *   measureSpacing: string,
 *   drawCanvas: ?OffscreenCanvas,
 *   drawContext: ?OffscreenCanvasRenderingContext2D,
 *   graphemes: ?,
 *   words: ?,
 *   string: function(number, number): string,
 *   spacing: function(number): string,
 *   measurer: function(): !OffscreenCanvasRenderingContext2D,
 *   isSpace: function(number): boolean,
 *   isIdeographic: function(number): boolean,
 *   closing: string,
 *   opening: string,
 *   breaks: function(number, number, boolean): boolean
 * }|undefined}
 */
var typesetCanvas;

/** @type {boolean|undefined} */
Object.prototype.unadjustedMovement;

/** @type {boolean|undefined} */
Object.prototype.willReadFrequently;

/** @type {number|undefined} */
WheelEvent.prototype.wheelDeltaX;

/** @type {number|undefined} */
WheelEvent.prototype.wheelDeltaY;

/** @type {number|undefined} */
Event.prototype.scale;

/** @type {number|undefined} */
Event.prototype.rotation;

/**
 * @constructor
 * @param {string=} locales
 * @param {{granularity: (string|undefined)}=} options
 */
Intl.Segmenter = function(locales, options) {};

/**
 * @param {string} input
 * @return {!Iterable<{segment: string, index: number, isWordLike: (boolean|undefined)}>}
 */
Intl.Segmenter.prototype.segment = function(input) {};
