/**
 * Draw a polygon on a canvas context
 * 
 * @param {CanvasRenderingContext2D} ctx - The canvas rendering context
 * @param {Array<{x: number, y: number}> | Array<number>} vertices - Array of vertex coordinates or flattened [x,y,x,y,...] numbers
 * @param {Object} [config={}] - Configuration for drawing
 * @param {number} [config.vertexRadius=12] - Radius of vertex circles (0 to hide)
 * @param {number} [config.lineWidth=2] - Width of polygon lines
 * @param {string} [config.lineColor='#2563eb'] - Color of polygon lines
 * @param {string} [config.vertexFillColor='#3b82f6'] - Fill color for vertex circles
 * @param {string} [config.vertexStrokeColor='#1d4ed8'] - Stroke color for vertex circles
 * @param {string} [config.vertexTextColor='#ffffff'] - Color for vertex numbers
 * @param {number} [config.fontSize=10] - Font size for vertex numbers (0 to hide)
 * @param {string} [config.fontFamily='Arial, sans-serif'] - Font family for vertex numbers
 * @param {boolean} [config.showArrows=true] - Whether to show directional arrows
 * @param {number} [config.arrowSize=10] - Size of directional arrows (0 to hide)
 * @param {number} [config.arrowSpacing=70] - Spacing between arrows along segments
 * @param {string} [config.arrowColor='#2563eb'] - Color of directional arrows
 * @param {boolean} [config.fill=true] - Whether to fill the polygon
 * @param {string} [config.fillColor='#d1e3ffff'] - Color to fill the polygon
 * @param {number} [config.shiftX=0] - Horizontal shift for all vertices
 * @param {number} [config.shiftY=0] - Vertical shift for all vertices
 * @param {string} [config.fillRule='nonzero'] - Fill rule for polygon ('nonzero' or 'evenodd')
 */
export const simpleConfig = {
    vertexRadius: 0,
    arrowSize: 0
}
export function mergeConfig(c1, c2) {
    return Object.assign({}, c1, c2);
}
export function drawPolygon(ctx, vertices, config = {}) {
    ctx.save();
    // Default values
    const defaults = {
        vertexRadius: 12,
        lineWidth: 2,
        lineColor: '#2563eb',
        vertexFillColor: '#3b82f6',
        vertexStrokeColor: '#1d4ed8',
        vertexTextColor: '#ffffff',
        fontSize: 10,
        fontFamily: 'Arial, sans-serif',
        showArrows: true,
        arrowSize: 10,
        arrowSpacing: 70,
        arrowColor: '#2563eb',
        fill: true,
        fillColor: '#d1e3ffff',
        shiftX: 0,
        shiftY: 0,
        fillRule: 'nonzero'
    };

    // Merge provided config with defaults
    config = Object.assign({}, defaults, config);

    if (!vertices || vertices.length === 0) return;

    // Split vertices into chains (loops) to support non-simple polygons
    const chains = [];
    let currentChain = [];

    if (typeof vertices[0] === 'number' || typeof vertices[0] === 'string') {
        for (let i = 0; i < vertices.length; i++) {
            if (typeof vertices[i] === 'string') {
                if (currentChain.length > 0) {
                    chains.push(currentChain);
                    currentChain = [];
                }
            } else {
                currentChain.push({
                    x: vertices[i] + config.shiftX,
                    y: vertices[i + 1] + config.shiftY
                });
                i++; // Skip 'y' coordinate
            }
        }
    } else {
        // Assume single chain of {x,y} objects
        currentChain = vertices.map(v => ({
            x: v.x + config.shiftX,
            y: v.y + config.shiftY
        }));
    }
    if (currentChain.length > 0) chains.push(currentChain);

    if (chains.length === 0) return;

    // Draw connecting lines for all chains
    ctx.beginPath();
    for (const chain of chains) {
        ctx.moveTo(chain[0].x, chain[0].y);
        for (let i = 1; i < chain.length; i++) {
            ctx.lineTo(chain[i].x, chain[i].y);
        }
        ctx.closePath();
    }

    if (config.fill) {
        ctx.fillStyle = config.fillColor;
        ctx.fill(config.fillRule);
    }
    ctx.strokeStyle = config.lineColor;
    ctx.lineWidth = config.lineWidth;
    if (config.lineWidth > 0) {
        ctx.stroke();
    }

    let globalVertexIndex = 0;

    for (const chain of chains) {
        // Draw arrows for each chain
        if (config.showArrows && config.arrowSize > 0 && config.lineWidth > 0) {
            ctx.fillStyle = config.arrowColor;
            for (let i = 0; i < chain.length; i++) {
                const v1 = chain[i];
                const v2 = chain[(i + 1) % chain.length];

                const dx = v2.x - v1.x;
                const dy = v2.y - v1.y;
                const len = Math.sqrt(dx * dx + dy * dy);

                if (len < config.vertexRadius * 2) continue;

                const angle = Math.atan2(dy, dx);
                const numArrows = Math.max(1, Math.floor(len / config.arrowSpacing));

                for (let j = 1; j <= numArrows; j++) {
                    const t = j / (numArrows + 1);
                    const posX = v1.x + dx * t;
                    const posY = v1.y + dy * t;

                    ctx.save();
                    ctx.translate(posX, posY);
                    ctx.rotate(angle);
                    ctx.beginPath();
                    ctx.moveTo(config.arrowSize, 0);
                    ctx.lineTo(-config.arrowSize, -config.arrowSize * 0.6);
                    ctx.lineTo(-config.arrowSize, config.arrowSize * 0.6);
                    ctx.closePath();
                    ctx.fill();
                    ctx.restore();
                }
            }
        }

        // Draw vertices for each chain
        if (config.vertexRadius > 0) {
            const drawNumbers = config.fontSize > 0;
            if (drawNumbers) {
                ctx.font = `bold ${config.fontSize}px ${config.fontFamily}`;
                ctx.textAlign = 'center';
                ctx.textBaseline = 'middle';
            }

            for (let i = 0; i < chain.length; i++) {
                const v = chain[i];
                ctx.beginPath();
                ctx.arc(v.x, v.y, config.vertexRadius, 0, Math.PI * 2);
                ctx.fillStyle = config.vertexFillColor;
                ctx.fill();
                ctx.strokeStyle = config.vertexStrokeColor;
                ctx.lineWidth = 2;
                ctx.stroke();

                if (drawNumbers) {
                    ctx.fillStyle = config.vertexTextColor;
                    ctx.fillText(globalVertexIndex.toString(), v.x, v.y);
                }
                globalVertexIndex++;
            }
        }
    }
    ctx.restore();
}

/**
 * Generate coordinates for a regular polygon
 * 
 * @param {number} n - Number of sides (default 6)
 * @param {number} centerX - X center coordinate (default 100)
 * @param {number} centerY - Y center coordinate (default 100)
 * @param {number} radius - Radius (default 50)
 * @returns {Array<number>} Flattened [x, y, x, y, ...] coordinates
 */
export function generateRegularPolygon(n = 6, centerX = 100, centerY = 100, radius = 50) {
    const vertices = [];
    const angleStep = (Math.PI * 2) / n;
    // Offset by -PI/2 to start the first vertex at the top
    const startAngle = -Math.PI / 2;

    for (let i = 0; i < n; i++) {
        const angle = startAngle + i * angleStep;
        vertices.push(centerX + radius * Math.cos(angle));
        vertices.push(centerY + radius * Math.sin(angle));
    }
    return vertices;
}
export function polygram(n,d=4,radius=75,centerX=100,centerY=100) {
    const initPoly = generateRegularPolygon(n,centerX,centerY,radius);
    const polys = [];
    for (let i=0,x=0; i < n; i += 1) {   
        polys.push(initPoly[x*2], initPoly[x*2+1]);
        x = (x+d) % n;
    }
    return polys;
}
// even simpler drawing
export function spoly(ctx,listOfLists) {
    const [first, ...rest] = listOfLists;
    ctx.beginPath();
    ctx.moveTo(...first);
    for(let i of rest) { ctx.lineTo(...i); }
    ctx.closePath();
    ctx.fill();
    ctx.stroke();
}
