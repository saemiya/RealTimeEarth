/* 生成五种无需外部贴图的 glTF 2.0 / GLB 载体模型。坐标：Y 向上、+Z 为机头/船头。 */
const fs = require('fs');
const path = require('path');

const OUTPUT = path.resolve(__dirname, '../Main/models/radiation-carriers');
const PALETTE = {
    light:   { color: [0.76, 0.85, 0.91, 1], metal: 0.48, rough: 0.52 },
    white:   { color: [0.91, 0.94, 0.96, 1], metal: 0.35, rough: 0.5 },
    navy:    { color: [0.10, 0.20, 0.32, 1], metal: 0.5, rough: 0.48 },
    dark:    { color: [0.055, 0.085, 0.12, 1], metal: 0.44, rough: 0.52 },
    glass:   { color: [0.09, 0.28, 0.41, 1], metal: 0.55, rough: 0.26 },
    steel:   { color: [0.42, 0.52, 0.59, 1], metal: 0.72, rough: 0.45 },
    red:     { color: [0.8, 0.17, 0.14, 1], metal: 0.25, rough: 0.55 },
    green:   { color: [0.12, 0.72, 0.44, 1], metal: 0.2, rough: 0.45 },
    gold:    { color: [0.78, 0.61, 0.24, 1], metal: 0.73, rough: 0.42 },
    solar:   { color: [0.035, 0.13, 0.36, 1], metal: 0.55, rough: 0.35 },
    rotor:   { color: [0.16, 0.20, 0.23, 1], metal: 0.4, rough: 0.58 }
};

class Model {
    constructor(name) { this.name = name; this.parts = new Map(); }

    triangle(material, a, b, c) {
        const ab = [b[0] - a[0], b[1] - a[1], b[2] - a[2]];
        const ac = [c[0] - a[0], c[1] - a[1], c[2] - a[2]];
        let n = [ab[1] * ac[2] - ab[2] * ac[1], ab[2] * ac[0] - ab[0] * ac[2], ab[0] * ac[1] - ab[1] * ac[0]];
        const length = Math.hypot(...n);
        if (length < 1e-8) return;
        n = n.map(value => value / length);
        if (!this.parts.has(material)) this.parts.set(material, { positions: [], normals: [] });
        const part = this.parts.get(material);
        for (const vertex of [a, b, c]) {
            part.positions.push(...vertex);
            part.normals.push(...n);
        }
    }

    quad(material, a, b, c, d) {
        this.triangle(material, a, b, c);
        this.triangle(material, a, c, d);
    }

    // 用 XZ 平面多边形拉伸机翼、甲板、旋翼叶片等薄结构。
    prism(material, outline, bottom, top) {
        const polygon = outline.slice();
        let area = 0;
        for (let i = 0; i < polygon.length; i++) {
            const p = polygon[i], q = polygon[(i + 1) % polygon.length];
            area += p[0] * q[1] - q[0] * p[1];
        }
        if (area < 0) polygon.reverse();
        const hi = polygon.map(([x, z]) => [x, top, z]);
        const lo = polygon.map(([x, z]) => [x, bottom, z]);
        for (let i = 1; i < polygon.length - 1; i++) {
            this.triangle(material, hi[0], hi[i + 1], hi[i]);
            this.triangle(material, lo[0], lo[i], lo[i + 1]);
        }
        for (let i = 0; i < polygon.length; i++) {
            const j = (i + 1) % polygon.length;
            this.quad(material, hi[i], hi[j], lo[j], lo[i]);
        }
    }

    box(material, x, y, z, width, height, length) {
        const a = width / 2, b = length / 2;
        this.prism(material, [[x - a, z - b], [x + a, z - b], [x + a, z + b], [x - a, z + b]], y - height / 2, y + height / 2);
    }

    fin(material, outline, x, thickness) {
        const left = outline.map(([y, z]) => [x - thickness / 2, y, z]);
        const right = outline.map(([y, z]) => [x + thickness / 2, y, z]);
        for (let i = 1; i < outline.length - 1; i++) {
            this.triangle(material, right[0], right[i], right[i + 1]);
            this.triangle(material, left[0], left[i + 1], left[i]);
        }
        for (let i = 0; i < outline.length; i++) {
            const j = (i + 1) % outline.length;
            this.quad(material, left[i], right[i], right[j], left[j]);
        }
    }

    // 多段椭圆截面形成尖鼻、机身和直升机机舱。
    fuselage(material, rings, sides = 16) {
        const ring = (section, i) => {
            const angle = 2 * Math.PI * i / sides;
            return [section.rx * Math.cos(angle), section.y + section.ry * Math.sin(angle), section.z];
        };
        for (let r = 0; r < rings.length - 1; r++) {
            for (let i = 0; i < sides; i++) {
                const a = ring(rings[r], i), b = ring(rings[r], i + 1);
                const c = ring(rings[r + 1], i + 1), d = ring(rings[r + 1], i);
                this.quad(material, a, b, c, d);
            }
        }
        for (let i = 0; i < sides; i++) {
            this.triangle(material, [0, rings[0].y, rings[0].z], ring(rings[0], i + 1), ring(rings[0], i));
            const last = rings[rings.length - 1];
            this.triangle(material, [0, last.y, last.z], ring(last, i), ring(last, i + 1));
        }
    }

    frustum(material, start, end, startRadius, endRadius, sides = 12) {
        const axis = end.map((value, i) => value - start[i]);
        const len = Math.hypot(...axis);
        if (len < 1e-8) return;
        const w = axis.map(value => value / len);
        const base = Math.abs(w[1]) < 0.9 ? [0, 1, 0] : [1, 0, 0];
        const u = [base[1] * w[2] - base[2] * w[1], base[2] * w[0] - base[0] * w[2], base[0] * w[1] - base[1] * w[0]];
        const unit = Math.hypot(...u);
        for (let i = 0; i < 3; i++) u[i] /= unit;
        const v = [w[1] * u[2] - w[2] * u[1], w[2] * u[0] - w[0] * u[2], w[0] * u[1] - w[1] * u[0]];
        const vertex = (center, radius, i) => {
            const angle = 2 * Math.PI * i / sides;
            return center.map((value, k) => value + radius * (u[k] * Math.cos(angle) + v[k] * Math.sin(angle)));
        };
        for (let i = 0; i < sides; i++) {
            const a = vertex(start, startRadius, i), b = vertex(start, startRadius, i + 1);
            const c = vertex(end, endRadius, i + 1), d = vertex(end, endRadius, i);
            this.quad(material, a, b, c, d);
            this.triangle(material, start, b, a);
            this.triangle(material, end, d, c);
        }
    }

    ellipsoid(material, center, radius, latSteps = 8, lonSteps = 12) {
        const vertex = (lat, lon) => [
            center[0] + radius[0] * Math.cos(lat) * Math.cos(lon),
            center[1] + radius[1] * Math.sin(lat),
            center[2] + radius[2] * Math.cos(lat) * Math.sin(lon)
        ];
        const add = (a, b, c) => {
            const ab = b.map((value, i) => value - a[i]);
            const ac = c.map((value, i) => value - a[i]);
            const normal = [ab[1] * ac[2] - ab[2] * ac[1], ab[2] * ac[0] - ab[0] * ac[2], ab[0] * ac[1] - ab[1] * ac[0]];
            const midpoint = a.map((value, i) => (value + b[i] + c[i]) / 3 - center[i]);
            if (normal.reduce((sum, value, i) => sum + value * midpoint[i], 0) < 0) this.triangle(material, a, c, b);
            else this.triangle(material, a, b, c);
        };
        for (let i = 0; i < latSteps; i++) {
            const low = -Math.PI / 2 + Math.PI * i / latSteps;
            const high = -Math.PI / 2 + Math.PI * (i + 1) / latSteps;
            for (let j = 0; j < lonSteps; j++) {
                const left = 2 * Math.PI * j / lonSteps;
                const right = 2 * Math.PI * (j + 1) / lonSteps;
                const a = vertex(low, left), b = vertex(low, right), c = vertex(high, right), d = vertex(high, left);
                add(a, b, c); add(a, c, d);
            }
        }
    }

    hull(material, outline, top, bottom) {
        const high = outline.map(([x, z]) => [x, top, z]);
        const low = outline.map(([x, z]) => [x * 0.72, bottom, z * 0.92]);
        for (let i = 1; i < outline.length - 1; i++) {
            this.triangle(material, high[0], high[i + 1], high[i]);
            this.triangle(material, low[0], low[i], low[i + 1]);
        }
        for (let i = 0; i < outline.length; i++) {
            const j = (i + 1) % outline.length;
            this.quad(material, high[i], high[j], low[j], low[i]);
        }
    }
}

function airplane() {
    const m = new Model('Airplane');
    m.fuselage('white', [
        { z: -8.5, y: 0, rx: 0.1, ry: 0.1 }, { z: -6.5, y: 0, rx: 0.5, ry: 0.55 },
        { z: -2, y: 0, rx: 0.9, ry: 0.85 }, { z: 3, y: 0, rx: 0.88, ry: 0.9 },
        { z: 6.4, y: 0, rx: 0.62, ry: 0.66 }, { z: 9.4, y: 0, rx: 0.025, ry: 0.025 }
    ]);
    m.prism('light', [[0.45, 1.6], [9.7, -3.1], [9.5, -4.1], [0.45, -1.8]], -0.12, 0.18);
    m.prism('light', [[-0.45, 1.6], [-9.7, -3.1], [-9.5, -4.1], [-0.45, -1.8]], -0.12, 0.18);
    m.prism('light', [[0.3, -5.8], [3.7, -7.2], [3.5, -8.0], [0.3, -7.3]], 0.15, 0.35);
    m.prism('light', [[-0.3, -5.8], [-3.7, -7.2], [-3.5, -8.0], [-0.3, -7.3]], 0.15, 0.35);
    m.fin('navy', [[0.25, -8.0], [0.25, -5.7], [2.7, -7.8], [2.7, -8.3]], 0, 0.2);
    m.ellipsoid('glass', [0, 0.72, 5.0], [0.56, 0.24, 1.35]);
    for (const x of [-2.5, 2.5]) {
        m.frustum('steel', [x, -0.52, -3.0], [x, -0.52, 1.2], 0.42, 0.38);
        m.frustum('dark', [x, -0.52, -3.05], [x, -0.52, -2.85], 0.35, 0.35);
    }
    m.ellipsoid('red', [-9.55, 0.08, -3.6], [0.18, 0.12, 0.18], 5, 8);
    m.ellipsoid('green', [9.55, 0.08, -3.6], [0.18, 0.12, 0.18], 5, 8);
    return m;
}

function ship() {
    const m = new Model('Ship');
    const outline = [[-5.5, -30], [5.5, -30], [6.4, -24], [6.4, 17], [4.8, 24], [0, 31], [-4.8, 24], [-6.4, 17], [-6.4, -24]];
    m.hull('navy', outline, 0.7, -3.8);
    m.prism('steel', outline.map(([x, z]) => [x * 0.93, z * 0.97]), 0.7, 0.95);
    m.box('light', 0, 2.6, -4, 8.5, 3.3, 19);
    m.box('white', 0, 5.3, 0, 7.1, 2.1, 9.2);
    m.box('glass', 0, 6.1, 4.7, 6.6, 1.25, 0.25);
    for (const side of [-1, 1]) {
        for (const z of [-11, -7, -3, 1, 5]) m.box('glass', side * 4.3, 3.2, z, 0.12, 0.8, 1.9);
    }
    m.frustum('steel', [0, 6.3, -3], [0, 12, -3], 0.2, 0.13);
    m.box('dark', 0, 11.3, -3, 5.6, 0.2, 0.35);
    m.frustum('dark', [0, 4.4, -10], [0, 7.6, -10], 1.1, 0.85);
    m.frustum('steel', [0, 1.0, 20], [0, 2.0, 20], 1.7, 1.25);
    m.frustum('dark', [0, 2.0, 20], [0, 2.0, 23.0], 0.37, 0.3);
    m.frustum('dark', [0, 0.98, -21], [0, 1.02, -21], 4.2, 4.2, 24);
    m.box('white', 0, 1.05, -21, 3.5, 0.05, 0.45);
    m.box('white', 0, 1.05, -21, 0.45, 0.05, 3.5);
    return m;
}

function drone() {
    const m = new Model('Drone');
    m.ellipsoid('dark', [0, 0, 0.2], [0.68, 0.24, 0.95]);
    m.ellipsoid('glass', [0, 0.13, 0.72], [0.39, 0.15, 0.34]);
    const corners = [[-1.7, -1.5], [1.7, -1.5], [-1.7, 1.5], [1.7, 1.5]];
    for (const [x, z] of corners) {
        m.frustum('steel', [x * 0.25, 0, z * 0.25], [x, 0.1, z], 0.11, 0.09, 8);
        m.frustum('dark', [x, 0.1, z], [x, 0.36, z], 0.19, 0.19, 10);
        m.prism('rotor', [[x - 0.9, z - 0.1], [x + 0.9, z - 0.1], [x + 0.9, z + 0.1], [x - 0.9, z + 0.1]], 0.34, 0.37);
        m.prism('rotor', [[x - 0.1, z - 0.9], [x + 0.1, z - 0.9], [x + 0.1, z + 0.9], [x - 0.1, z + 0.9]], 0.34, 0.37);
        m.ellipsoid(z > 0 ? 'green' : 'red', [x, 0.02, z], [0.11, 0.09, 0.11], 5, 8);
    }
    for (const x of [-0.45, 0.45]) {
        m.frustum('steel', [x, -0.1, -0.45], [x * 1.5, -0.7, -0.45], 0.06, 0.06, 8);
        m.box('steel', x * 1.5, -0.72, -0.35, 0.06, 0.06, 1.4);
    }
    m.frustum('steel', [0, -0.2, 0.52], [0, -0.48, 0.52], 0.08, 0.08, 8);
    m.ellipsoid('glass', [0, -0.52, 0.65], [0.22, 0.2, 0.2], 6, 10);
    return m;
}

function helicopter() {
    const m = new Model('Helicopter');
    m.fuselage('light', [
        { z: -5.0, y: 0, rx: 0.25, ry: 0.25 }, { z: -3.5, y: 0, rx: 1.05, ry: 0.85 },
        { z: 0, y: 0, rx: 1.25, ry: 1.05 }, { z: 3.5, y: 0, rx: 1.05, ry: 0.95 },
        { z: 5.0, y: 0.1, rx: 0.2, ry: 0.25 }
    ]);
    m.ellipsoid('glass', [0, 0.45, 3.55], [0.93, 0.53, 1.05]);
    m.frustum('light', [0, 0.1, -3.5], [0, 0.2, -10.5], 0.45, 0.19, 10);
    m.fin('navy', [[0.15, -10.7], [0.15, -8.7], [2.05, -10.2], [2.05, -10.7]], 0, 0.13);
    m.frustum('steel', [0, 0.95, 0], [0, 1.85, 0], 0.18, 0.17);
    m.frustum('dark', [0, 1.85, 0], [0, 2.02, 0], 0.42, 0.42);
    m.prism('rotor', [[-7.0, -0.38], [7.0, -0.38], [7.0, 0.38], [-7.0, 0.38]], 1.97, 2.04);
    m.box('rotor', 0, 1.98, 0, 0.7, 0.07, 9.0);
    m.frustum('dark', [-0.16, 0.8, -10.15], [0.16, 0.8, -10.15], 0.25, 0.25, 8);
    m.box('rotor', 0.18, 0.8, -10.15, 0.05, 1.9, 0.14);
    m.box('rotor', 0.18, 0.8, -10.15, 0.05, 0.14, 1.9);
    for (const x of [-1.15, 1.15]) {
        m.box('steel', x, -1.48, 0, 0.13, 0.13, 8.2);
        for (const z of [-2, 2]) m.frustum('steel', [x * 0.65, -0.68, z], [x, -1.48, z], 0.07, 0.07, 8);
    }
    m.ellipsoid('red', [-1.12, 0, 1.5], [0.11, 0.11, 0.11], 5, 8);
    m.ellipsoid('green', [1.12, 0, 1.5], [0.11, 0.11, 0.11], 5, 8);
    return m;
}

function satellite() {
    const m = new Model('Satellite');
    m.box('gold', 0, 0, 0, 1.5, 1.5, 1.8);
    m.box('dark', 0, 0, 0.91, 1.16, 1.15, 0.05);
    m.box('steel', 0, 0, -0.92, 0.9, 0.9, 0.08);
    for (const side of [-1, 1]) {
        m.frustum('steel', [side * 0.75, 0, 0], [side * 1.3, 0, 0], 0.07, 0.07, 8);
        for (let panel = 0; panel < 3; panel++) {
            const x = side * (1.3 + panel * 1.2 + 0.58);
            m.box('gold', x, 0, 0, 1.18, 0.09, 2.45);
            m.box('solar', x, 0.055, 0, 1.08, 0.025, 2.33);
            for (const z of [-0.58, 0, 0.58]) m.box('steel', x, 0.074, z, 1.07, 0.012, 0.018);
            for (const dx of [-0.27, 0.27]) m.box('steel', x + dx, 0.074, 0, 0.018, 0.012, 2.31);
        }
    }
    m.frustum('steel', [0, 0.75, 0], [0, 1.65, 0], 0.09, 0.08, 8);
    m.frustum('light', [0, 1.65, 0], [0, 1.83, 0], 0.62, 0.26, 16);
    m.frustum('steel', [0, 0, 0.9], [0, 0, 1.7], 0.07, 0.07, 8);
    m.frustum('gold', [0, 0, 1.7], [0, 0, 1.95], 0.66, 0.17, 16);
    m.frustum('dark', [0, 0, -0.9], [0, 0, -1.2], 0.36, 0.48, 12);
    m.ellipsoid('green', [0.6, 0.64, 0.7], [0.1, 0.1, 0.1], 5, 8);
    return m;
}

function writeGlb(model, filePath) {
    const gltf = {
        asset: { version: '2.0', generator: 'GISMap procedural carrier generator' },
        scene: 0,
        scenes: [{ nodes: [0] }],
        nodes: [{ name: model.name, mesh: 0 }],
        meshes: [{ name: model.name, primitives: [] }],
        materials: [], accessors: [], bufferViews: [], buffers: [{ byteLength: 0 }]
    };
    const chunks = [];
    let offset = 0;
    function appendFloatArray(values) {
        const data = Buffer.from(new Float32Array(values).buffer);
        const view = gltf.bufferViews.push({ buffer: 0, byteOffset: offset, byteLength: data.length, target: 34962 }) - 1;
        chunks.push(data);
        offset += data.length;
        return view;
    }
    for (const [materialName, part] of model.parts) {
        if (!part.positions.length) continue;
        const positionView = appendFloatArray(part.positions);
        const normalView = appendFloatArray(part.normals);
        const min = [Infinity, Infinity, Infinity], max = [-Infinity, -Infinity, -Infinity];
        for (let i = 0; i < part.positions.length; i += 3) {
            for (let axis = 0; axis < 3; axis++) {
                // Accessor bounds must describe the stored float32 values, not the source doubles.
                const value = Math.fround(part.positions[i + axis]);
                min[axis] = Math.min(min[axis], value);
                max[axis] = Math.max(max[axis], value);
            }
        }
        const count = part.positions.length / 3;
        const position = gltf.accessors.push({ bufferView: positionView, componentType: 5126, count, type: 'VEC3', min, max }) - 1;
        const normal = gltf.accessors.push({ bufferView: normalView, componentType: 5126, count, type: 'VEC3' }) - 1;
        const style = PALETTE[materialName];
        const material = gltf.materials.push({
            name: materialName,
            doubleSided: true,
            pbrMetallicRoughness: {
                baseColorFactor: style.color,
                metallicFactor: style.metal,
                roughnessFactor: style.rough
            }
        }) - 1;
        gltf.meshes[0].primitives.push({ attributes: { POSITION: position, NORMAL: normal }, material, mode: 4 });
    }
    gltf.buffers[0].byteLength = offset;
    const binary = Buffer.concat(chunks);
    let json = Buffer.from(JSON.stringify(gltf), 'utf8');
    json = Buffer.concat([json, Buffer.alloc((4 - json.length % 4) % 4, 0x20)]);
    const total = 12 + 8 + json.length + 8 + binary.length;
    const file = Buffer.alloc(total);
    file.write('glTF', 0, 'ascii');
    file.writeUInt32LE(2, 4);
    file.writeUInt32LE(total, 8);
    file.writeUInt32LE(json.length, 12);
    file.write('JSON', 16, 'ascii');
    json.copy(file, 20);
    const binHeader = 20 + json.length;
    file.writeUInt32LE(binary.length, binHeader);
    file.write('BIN\0', binHeader + 4, 'ascii');
    binary.copy(file, binHeader + 8);
    fs.writeFileSync(filePath, file);
    return { bytes: total, triangles: Array.from(model.parts.values()).reduce((sum, part) => sum + part.positions.length / 9, 0) };
}

fs.mkdirSync(OUTPUT, { recursive: true });
for (const [name, factory] of Object.entries({ airplane, ship, drone, helicopter, satellite })) {
    const result = writeGlb(factory(), path.join(OUTPUT, name + '.glb'));
    console.log(`${name}.glb: ${result.bytes} bytes, ${result.triangles} triangles`);
}
