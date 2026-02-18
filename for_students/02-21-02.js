/**
 * 02-21-02.js - a simple JavaScript file that gets loaded with
 * page 4 of Workbook 4 (CS559).
 *
 * written by Michael Gleicher, January 2019
 * modified January 2020
 *
 */

// @ts-check
/* jshint -W069, esversion:6 */

import * as utilities from "../libs/CS559/dots.js";

/**
 * TwoDots - a function for the student to write
 * Notice that it gets the two points and the context as arguments
 * This function should apply a transformation
 *
 * You must write this function using transform.
 * There should not be any rotate, translate or scale function calls.
 *
 * @param {CanvasRenderingContext2D} context
 * @param {number} x1
 * @param {number} y1
 * @param {number} x2
 * @param {number} y2
 */
function twoDots(context, x1, y1, x2, y2) {
    const dx = x2 - x1;
    const dy = y2 - y1;
    const theta = Math.atan2(dy, dx);
    const distance = Math.hypot(dx, dy);
    const scale = distance / 10;

    let a = scale * Math.cos(theta);
    let b = scale * Math.sin(theta);
    let c = -scale * Math.sin(theta);
    let d = scale * Math.cos(theta);
    let e = x1;
    let f = y1;
    context.transform(a, b, c, d, e, f);
}

// setup and start the program
utilities.setup("canvas1", twoDots, "black");

// 2026 Workbook
