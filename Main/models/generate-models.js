/**
 * generate-models.js
 * 生成简单的 satellite.glb 和 vehicle.glb 3D 模型
 * 用法: node generate-models.js
 */

const fs = require('fs');
const path = require('path');

// ========== GLB 写入工具 ==========

function writeGLB(filePath, jsonData, binData) {
    // JSON chunk
    let jsonStr = JSON.stringify(jsonData);
    // 对齐到 4 字节
    while (jsonStr.length % 4 !== 0) jsonStr += ' ';
    const jsonBuf = Buffer.from(jsonStr, 'utf8');

    // BIN chunk (optional)
    const binBuf = binData ? Buffer.from(binData) : Buffer.alloc(0);
    while (binBuf.length % 4 !== 0) {
        // pad
    }

    // GLB Header: magic(4) + version(4) + totalLength(4)
    const totalLen = 12 + 8 + jsonBuf.length + (binBuf.length > 0 ? 8 + binBuf.length : 0);
    const header = Buffer.alloc(12);
    header.writeUInt32LE(0x46546C67, 0); // magic "glTF"
    header.writeUInt32LE(2, 4);            // version 2
    header.writeUInt32LE(totalLen, 8);

    // JSON chunk header: length(4) + type(4) -- type 0x4E4F534A = "JSON"
    const jsonChunkHdr = Buffer.alloc(8);
    jsonChunkHdr.writeUInt32LE(jsonBuf.length, 0);
    jsonChunkHdr.writeUInt32LE(0x4E4F534A, 4); // 'JSON'

    // Combine
    const parts = [header, jsonChunkHdr, jsonBuf];
    if (binBuf.length > 0) {
        const binChunkHdr = Buffer.alloc(8);
        binChunkHdr.writeUInt32LE(binBuf.length, 0);
        binChunkHdr.writeUInt32LE(0x004E4942, 4); // 'BIN\0'
        parts.push(binChunkHdr, binBuf);
    }

    fs.writeFileSync(filePath, Buffer.concat(parts));
    console.log('Wrote:', filePath, `(${(totalLen / 1024).toFixed(1)} KB)`);
}

// ========== 辅助: 构建立方体 ==========
function cubeVertices(sx, sy, sz, cx, cy, cz) {
    // 半尺寸
    const hx = sx / 2, hy = sy / 2, hz = sz / 2;
    // 8 vertices
    const v = [
        cx-hx, cy-hy, cz-hz,  cx+hx, cy-hy, cz-hz,  cx+hx, cy+hy, cz-hz,  cx-hx, cy+hy, cz-hz,
        cx-hx, cy-hy, cz+hz,  cx+hx, cy-hy, cz+hz,  cx+hx, cy+hy, cz+hz,  cx-hx, cy+hy, cz+hz,
    ];
    // 36 indices (6 faces * 2 triangles * 3 vertices)
    const idx = [
        0,1,2, 0,2,3,   // front
        4,5,6, 4,6,7,   // back
        0,4,7, 0,7,3,   // left
        1,5,6, 1,6,2,   // right
        3,2,6, 3,6,7,   // top
        0,1,5, 0,5,4,   // bottom
    ];
    return { vertices: v, indices: idx };
}

// 法线数据（与顶点一一对应，需要展开）
function computeFlatNormals(vertices, indices) {
    const normals = new Array(vertices.length).fill(0);
    // 为每个顶点累积面法线
    for (let i = 0; i < indices.length; i += 3) {
        const a = indices[i] * 3, b = indices[i+1] * 3, c = indices[i+2] * 3;
        const ax = vertices[a], ay = vertices[a+1], az = vertices[a+2];
        const bx = vertices[b], by = vertices[b+1], bz = vertices[b+2];
        const cx = vertices[c], cy = vertices[c+1], cz = vertices[c+2];
        const ux = bx-ax, uy = by-ay, uz = bz-az;
        const vx = cx-ax, vy = cy-ay, vz = cz-az;
        const nx = uy*vz - uz*vy, ny = uz*vx - ux*vz, nz = ux*vy - uy*vx;
        const len = Math.sqrt(nx*nx + ny*ny + nz*nz) || 1;
        normals[a] = nx/len; normals[a+1] = ny/len; normals[a+2] = nz/len;
    }
    return normals;
}

// 合并多个立方体
function mergeGeometry(parts) {
    let vertices = [], indices = [], normals = [];
    let idxOffset = 0;
    for (const p of parts) {
        const { vertices: v, indices: i } = cubeVertices(p.sx, p.sy, p.sz, p.cx, p.cy, p.cz);
        const n = computeFlatNormals(v, i);
        for (let j = 0; j < i.length; j++) i[j] += idxOffset;
        vertices.push(...v);
        indices.push(...i);
        normals.push(...n);
        idxOffset += v.length / 3;
    }
    // Interleave: position(3) + normal(3) = 6 floats per vertex
    const stride = 6;
    const vertexCount = vertices.length / 3;
    const interleaved = new Float32Array(vertexCount * stride);
    for (let i = 0; i < vertexCount; i++) {
        interleaved[i * stride + 0] = vertices[i * 3 + 0];
        interleaved[i * stride + 1] = vertices[i * 3 + 1];
        interleaved[i * stride + 2] = vertices[i * 3 + 2];
        interleaved[i * stride + 3] = normals[i * 3 + 0];
        interleaved[i * stride + 4] = normals[i * 3 + 1];
        interleaved[i * stride + 5] = normals[i * 3 + 2];
    }
    return {
        buffer: Buffer.from(interleaved.buffer),
        indices: new Uint16Array(indices),  // use Uint16 for < 65535 vertices
        vertexCount,
        indexCount: indices.length
    };
}

// ========== 卫星模型 ==========
function buildSatellite() {
    const geom = mergeGeometry([
        // 主体 (接近立方体)
        { sx: 0.6, sy: 0.6, sz: 0.6, cx: 0, cy: 0, cz: 0 },
        // 左太阳能板
        { sx: 0.06, sy: 1.4, sz: 0.5, cx: -0.45, cy: 0, cz: 0 },
        // 右太阳能板
        { sx: 0.06, sy: 1.4, sz: 0.5, cx: 0.45, cy: 0, cz: 0 },
        // 天线杆
        { sx: 0.04, sy: 0.4, sz: 0.04, cx: 0, cy: 0.5, cz: 0 },
        // 天线盘
        { sx: 0.25, sy: 0.04, sz: 0.25, cx: 0, cy: 0.7, cz: 0 },
    ]);

    const binBuffer = Buffer.concat([
        geom.buffer,
        Buffer.from(geom.indices.buffer)
    ]);

    const gltf = {
        asset: { version: "2.0", generator: "cesium-models" },
        scene: 0,
        scenes: [{ nodes: [0] }],
        nodes: [{ mesh: 0 }],
        meshes: [{
            primitives: [{
                attributes: {
                    POSITION: 0,
                    NORMAL: 1
                },
                indices: 2,
                material: 0
            }]
        }],
        accessors: [
            { bufferView: 0, componentType: 5126, count: geom.vertexCount, type: "VEC3",
              min: [-1, -1, -1], max: [1, 1, 1] },
            { bufferView: 1, componentType: 5126, count: geom.vertexCount, type: "VEC3" },
            { bufferView: 2, componentType: 5123, count: geom.indexCount, type: "SCALAR" }
        ],
        bufferViews: [
            { buffer: 0, byteOffset: 0, byteLength: geom.buffer.length, byteStride: 24, target: 34962 },
            { buffer: 0, byteOffset: 12, byteLength: geom.buffer.length - 12, byteStride: 24, target: 34962 },
            { buffer: 0, byteOffset: geom.buffer.length, byteLength: geom.indices.length * 2, target: 34963 }
        ],
        buffers: [{ byteLength: binBuffer.length }],
        materials: [{
            pbrMetallicRoughness: {
                baseColorFactor: [0.9, 0.85, 0.8, 1],
                metallicFactor: 0.6,
                roughnessFactor: 0.4
            }
        }]
    };

    writeGLB(path.join(__dirname, 'satellite.glb'), gltf, binBuffer);
}

// ========== 车辆模型 ==========
function buildVehicle() {
    const geom = mergeGeometry([
        // 车身下部
        { sx: 1.6, sy: 0.4, sz: 0.8, cx: 0, cy: 0.3, cz: 0 },
        // 驾驶室
        { sx: 0.8, sy: 0.4, sz: 0.75, cx: 0, cy: 0.7, cz: 0 },
        // 左前轮
        { sx: 0.15, sy: 0.3, sz: 0.1, cx: -0.55, cy: 0.05, cz: 0.35 },
        // 右前轮
        { sx: 0.15, sy: 0.3, sz: 0.1, cx: 0.55, cy: 0.05, cz: 0.35 },
        // 左后轮
        { sx: 0.15, sy: 0.3, sz: 0.1, cx: -0.55, cy: 0.05, cz: -0.35 },
        // 右后轮
        { sx: 0.15, sy: 0.3, sz: 0.1, cx: 0.55, cy: 0.05, cz: -0.35 },
    ]);

    const binBuffer = Buffer.concat([
        geom.buffer,
        Buffer.from(geom.indices.buffer)
    ]);

    const gltf = {
        asset: { version: "2.0", generator: "cesium-models" },
        scene: 0,
        scenes: [{ nodes: [0] }],
        nodes: [{ mesh: 0 }],
        meshes: [{
            primitives: [{
                attributes: {
                    POSITION: 0,
                    NORMAL: 1
                },
                indices: 2,
                material: 0
            }]
        }],
        accessors: [
            { bufferView: 0, componentType: 5126, count: geom.vertexCount, type: "VEC3",
              min: [-1, -1, -1], max: [1, 1, 1] },
            { bufferView: 1, componentType: 5126, count: geom.vertexCount, type: "VEC3" },
            { bufferView: 2, componentType: 5123, count: geom.indexCount, type: "SCALAR" }
        ],
        bufferViews: [
            { buffer: 0, byteOffset: 0, byteLength: geom.buffer.length, byteStride: 24, target: 34962 },
            { buffer: 0, byteOffset: 12, byteLength: geom.buffer.length - 12, byteStride: 24, target: 34962 },
            { buffer: 0, byteOffset: geom.buffer.length, byteLength: geom.indices.length * 2, target: 34963 }
        ],
        buffers: [{ byteLength: binBuffer.length }],
        materials: [{
            pbrMetallicRoughness: {
                baseColorFactor: [0.3, 0.5, 0.9, 1],
                metallicFactor: 0.4,
                roughnessFactor: 0.5
            }
        }]
    };

    writeGLB(path.join(__dirname, 'vehicle.glb'), gltf, binBuffer);
}

// ========== 生成 ==========
buildSatellite();
buildVehicle();
console.log('Done! Models generated in', __dirname);
