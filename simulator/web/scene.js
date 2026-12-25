// The 3D stage: a relief map with two radios, the radio taken apart, and its board with currents.
// Lengths inside a radio are millimetres of the CAD model; the relief is a symbol, its distance scale is logarithmic.
import * as THREE from "three";
import { OrbitControls } from "./vendor/OrbitControls.js";
import { RoomEnvironment } from "./vendor/RoomEnvironment.js";

const PAPER = 0xf2efe9, RED = 0xff4a22, AMBER = 0xf0a93a, STONE = 0xc8c2b6;
const SCALE = 0.17, FOOT = 62.6;
const calm = matchMedia("(prefers-reduced-motion: reduce)").matches;
const clamp = THREE.MathUtils.clamp, lerp = THREE.MathUtils.lerp;
const rgb = ([r, g, b]) => new THREE.Color().setRGB(r / 255, g / 255, b / 255, THREE.SRGBColorSpace);
const ease = t => 1 - Math.pow(1 - t, 4);

// Repeatable random numbers: the forest stands still between visits.
function dice(seed) {
  return () => {
    seed = (seed + 0x6d2b79f5) | 0;
    let t = Math.imul(seed ^ (seed >>> 15), 1 | seed);
    t = (t + Math.imul(t ^ (t >>> 7), 61 | t)) ^ t;
    return ((t ^ (t >>> 14)) >>> 0) / 4294967296;
  };
}

// ---------------------------------------------------------------- CAD model of the case
async function loadCase() {
  const data = await (await fetch("mk4a.mesh")).arrayBuffer();
  const size = new DataView(data).getUint32(4, true), base = 8 + size;
  const head = JSON.parse(new TextDecoder().decode(new Uint8Array(data, 8, size)));
  for (const p of head.parts) {
    const g = new THREE.BufferGeometry(), n = p.verts;
    // The file keeps 0.02 mm steps, four numbers for each point.
    g.setAttribute("position", new THREE.BufferAttribute(Float32Array.from(new Int16Array(data, base + p.at, n * 4), x => x / 50), 4));
    const flat = new Float32Array(n * 3), packed = g.attributes.position.array;
    for (let k = 0; k < n; k++) flat.set(packed.subarray(k * 4, k * 4 + 3), k * 3);
    g.setAttribute("position", new THREE.BufferAttribute(flat, 3));
    const normal = new Int8Array(data, base + p.at + n * 8, n * 4), three = new Float32Array(n * 3);
    for (let k = 0; k < n; k++) for (let c = 0; c < 3; c++) three[k * 3 + c] = normal[k * 4 + c] / 127;
    g.setAttribute("normal", new THREE.BufferAttribute(three, 3));
    g.setIndex(new THREE.BufferAttribute(new Uint32Array(data, base + p.at + n * 12, p.tris * 3), 1));
    p.geometry = g;
  }
  return head;
}

function solid(s) {
  if (s.kind === "cylinder") {
    const a = new THREE.Vector3(...s.p1), b = new THREE.Vector3(...s.p2), way = b.clone().sub(a);
    const g = new THREE.CylinderGeometry(s.r2 ?? s.r1, s.r1, way.length(), 28);
    g.applyQuaternion(new THREE.Quaternion().setFromUnitVectors(new THREE.Vector3(0, 1, 0), way.normalize()));
    return g.translate(...a.add(b).multiplyScalar(0.5));
  }
  if (s.kind === "box" || s.kind === "rounded_box") return new THREE.BoxGeometry(...s.size).translate(...s.center);
  return null;
}

// Where every module goes when the radio is taken apart, mm.
const apart = {
  "01": [0, 0, 150], "06": [0, 0, 185], "07": [0, 0, 185], "7B": [0, 0, 166], "19": [0, 0, 176], "12": [0, 0, 96], "18": [0, 0, 96], "02": [0, 0, 42],
  "03": [0, 0, -44], "04": [-26, 0, -96], "13": [-26, 0, -96], "05": [-26, 0, -132], "08": [26, 0, -96], "14": [26, 0, -124],
  "15": [26, 0, -124], "09": [26, 0, -156], "10": [26, -34, -96], "16": [0, 0, -44], "20": [0, 0, -44]
};

function buildRadio(head, screen) {
  const root = new THREE.Group(), modules = [];
  root.scale.setScalar(SCALE);
  const add = (key, geometry, material) => {
    const mesh = new THREE.Mesh(geometry, material);
    mesh.castShadow = mesh.receiveShadow = true;
    mesh.userData.key = key;
    root.add(mesh);
    modules.push({ key, mesh, way: new THREE.Vector3(...(apart[key] ?? [0, 0, 0])) });
    return mesh;
  };
  for (const p of head.parts) {
    const key = p.name.slice(0, 2), tough = key === "07" || key === "02";
    const material = new THREE.MeshStandardMaterial({ color: rgb(p.color), roughness: key === "06" ? 0.42 : 0.72, metalness: key === "06" ? 0.55 : 0.04 });
    if (key === "07") material.color.set(0xe0451f);
    if (key === "7B") material.color.set(0xff2a12), material.emissive.set(0x7a0d00), material.roughness = 0.35;
    if (!tough && (key === "01" || key === "03" || key === "08" || key === "05")) material.color.multiplyScalar(1.25);
    add(key, p.geometry, material);
  }
  for (const s of head.solids) {
    const g = solid(s);
    if (!g || s.body === "C6_IPS_Active_Matrix" || /ORing/.test(s.body)) continue;
    const shiny = /Metal|Chrome|Brass|Nickel|Steel|Stainless|Shield|Terminals/.test(s.body), glass = /Lens/.test(s.body);
    const mesh = add(s.group, g, glass ? new THREE.MeshPhysicalMaterial({ color: 0xffffff, transparent: true, opacity: 0.12, roughness: 0.04, clearcoat: 1 })
      : new THREE.MeshStandardMaterial({ color: rgb(s.color), roughness: shiny ? 0.28 : 0.6, metalness: shiny ? 0.85 : 0.05 }));
    mesh.userData.body = s.body;
    if (glass) mesh.castShadow = false;
    if (s.body === "Rear_OLED_Polycarbonate_Lens") modules.at(-1).way.set(-34, 0, -140);
  }
  const seal = new THREE.Shape(), hole = new THREE.Path(), frame = (path, w, h) => path.moveTo(-w, -h).lineTo(w, -h).lineTo(w, h).lineTo(-w, h).lineTo(-w, -h);
  frame(seal, 41.6, 56.6);
  frame(hole, 40, 55);
  seal.holes.push(hole);
  add("20", new THREE.ExtrudeGeometry(seal, { depth: 1.1, bevelEnabled: false }).translate(0, 0, 1.4), new THREE.MeshStandardMaterial({ color: 0xec6224, roughness: 0.7 }));
  const picture = new THREE.CanvasTexture(screen);
  picture.colorSpace = THREE.SRGBColorSpace;
  picture.anisotropy = 8;
  picture.generateMipmaps = false;
  picture.minFilter = THREE.LinearFilter;
  const face = add("12", new THREE.PlaneGeometry(17.39, 32.35).translate(4, 28.5, 18.5), new THREE.MeshBasicMaterial({ map: picture, toneMapped: false }));
  face.castShadow = false;
  // The button is 3.8 mm wide; a finger or a mouse gets the whole pocket under the cover.
  const pocket = new THREE.Mesh(new THREE.CircleGeometry(6.4, 24).translate(-18.5, -22, 25.7), new THREE.MeshBasicMaterial({ colorWrite: false, depthWrite: false }));
  pocket.userData.key = "7B";
  modules.find(m => m.key === "7B").mesh.add(pocket);
  const tip = new THREE.Object3D();
  tip.position.set(-25.2, 118, -13.8);
  root.add(tip);
  return { root, modules, picture, tip, knob: modules.find(m => m.key === "06"), cover: modules.find(m => m.key === "07"), button: modules.find(m => m.key === "7B"), pocket, turn: 0, lid: 0, mast: null };
}

// ---------------------------------------------------------------- the 50x70 mm board
const PITCH = 2.54, TOP = 0.8;
const holeAt = h => new THREE.Vector3((h % 18 - 8.5) * PITCH, (11.5 - Math.floor(h / 18)) * PITCH, 0);
const kinds = { Header: 0, Resistor: 1, Capacitor: 2, Supercap: 3, Fuse: 4, D1n4148: 5, D1n5819: 6, D1n5822: 7, Bc337: 8, Cell: 9, Cd4013: 10 };

function textured(width, height, draw) {
  const canvas = document.createElement("canvas");
  canvas.width = width;
  canvas.height = height;
  draw(canvas.getContext("2d"), width, height);
  const map = new THREE.CanvasTexture(canvas);
  map.colorSpace = THREE.SRGBColorSpace;
  map.anisotropy = 8;
  return map;
}
const metal = (color = 0xc9ced4) => new THREE.MeshStandardMaterial({ color, roughness: 0.3, metalness: 0.9 });
const plastic = (color, roughness = 0.55) => new THREE.MeshStandardMaterial({ color, roughness });

function bands(ohm) {
  const colours = [0x1a1a1a, 0x7a4320, 0xc8281e, 0xe2701c, 0xe5c318, 0x2f8f3c, 0x2458b8, 0x7b3fa0, 0x808488, 0xf0f0f0];
  if (ohm < 1) return [colours[0]];
  let power = Math.floor(Math.log10(ohm)) - 1, two = Math.round(ohm / 10 ** power);
  return [colours[Math.floor(two / 10)], colours[two % 10], power >= 0 ? colours[power] : 0xc9a227, 0xc9a227];
}

function lead(from, to, high, radius = 0.32) {
  const a = from.clone().setZ(-TOP - 0.6), b = to.clone().setZ(-TOP - 0.6), g = new THREE.Group(), m = metal();
  const path = new THREE.CurvePath(), up1 = from.clone().setZ(high), up2 = to.clone().setZ(high);
  for (const [p, q] of [[a, up1], [up1, up2], [up2, b]]) path.add(new THREE.LineCurve3(p, q));
  g.add(new THREE.Mesh(new THREE.TubeGeometry(path, 24, radius, 6), m));
  return g;
}
function axial(p, length, radius, paint, stripes) {
  const from = holeAt(p.pins[0][0]), to = holeAt(p.pins.at(-1)[0]), way = to.clone().sub(from), high = TOP + radius + 0.15;
  const g = lead(from, to, high);
  const barrel = new THREE.Group(), body = new THREE.Mesh(new THREE.CapsuleGeometry(radius, Math.max(0.5, length - radius * 2), 6, 20), plastic(paint, 0.45));
  barrel.add(body);
  for (const [at, color, wide] of stripes) {
    const ring = new THREE.Mesh(new THREE.CylinderGeometry(radius * 1.03, radius * 1.03, wide, 20, 1, true), plastic(color, 0.5));
    ring.position.y = at * length;
    barrel.add(ring);
  }
  barrel.position.copy(from.clone().add(to).multiplyScalar(0.5)).setZ(high);
  barrel.quaternion.setFromUnitVectors(new THREE.Vector3(0, 1, 0), way.normalize());
  g.add(barrel);
  return g;
}

function buildPart(p, value) {
  const span = holeAt(p.pins[0][0]).distanceTo(holeAt(p.pins.at(-1)[0]));
  const [c0, r0, c1, r1] = p.body, cx = ((c0 + c1) / 2 - 8.5) * PITCH, cy = (11.5 - ((r0 + r1) / 2 - 1)) * PITCH;
  const label = (text, w, h, z, ink = "#e9ebee", back = null) => {
    const map = textured(512, Math.round(512 * h / w), (pen, W, H) => {
      if (back) pen.fillStyle = back, pen.fillRect(0, 0, W, H);
      pen.fillStyle = ink;
      pen.textAlign = "center";
      pen.textBaseline = "middle";
      const lines = text.split("\n");
      lines.forEach((line, k) => {
        pen.font = `600 ${Math.min(H / lines.length * 0.62, W / line.length * 1.5)}px "JetBrains Mono", monospace`;
        pen.fillText(line, W / 2, H * (k + 0.5) / lines.length);
      });
    });
    const plate = new THREE.Mesh(new THREE.PlaneGeometry(w, h), new THREE.MeshBasicMaterial({ map, transparent: true, toneMapped: false }));
    plate.position.set(cx, cy, z);
    return plate;
  };
  const g = new THREE.Group();
  switch (p.kind) {
    case kinds.Resistor:
      return axial(p, clamp(span * 0.72, 3.4, 6.3), 1.15, 0xd9bf94, bands(value).map((c, k, all) => [0.3 - 0.6 * k / Math.max(1, all.length - 1) * (all.length > 1), c, 0.55]));
    case kinds.D1n4148: return axial(p, 4.0, 0.95, 0xb8562c, [[0.3, 0x151515, 0.8]]);
    case kinds.D1n5819: return axial(p, clamp(span * 0.6, 4, 5.2), 1.35, 0x1d1f22, [[0.32, 0xd3d6da, 0.8]]);
    case kinds.D1n5822: return axial(p, 8.6, 2.5, 0x1d1f22, [[0.34, 0xd3d6da, 1.3]]);
    case kinds.Capacitor:
    case kinds.Fuse: {
      const from = holeAt(p.pins[0][0]), to = holeAt(p.pins.at(-1)[0]), fuse = p.kind === kinds.Fuse, r = fuse ? 3.6 : 2.1;
      const middle = from.clone().add(to).multiplyScalar(0.5), disc = new THREE.Mesh(new THREE.SphereGeometry(r, 24, 16), plastic(fuse ? 0xd9a520 : 0xc98a2b, 0.4));
      disc.scale.set(1, 1, 0.34);
      disc.rotation.set(Math.PI / 2, Math.atan2(to.y - from.y, to.x - from.x), 0, "ZXY");
      disc.position.copy(middle).setZ(TOP + r + 0.8);
      for (const at of [from, to]) {
        const leg = new THREE.Mesh(new THREE.CylinderGeometry(0.28, 0.28, r + 2.4, 8), metal());
        leg.rotation.x = Math.PI / 2;
        leg.position.copy(at).lerp(middle, 0.12).setZ(TOP + r / 2 - 0.6);
        g.add(leg);
      }
      g.add(disc);
      return g;
    }
    case kinds.Supercap: {
      const can = new THREE.Mesh(new THREE.CylinderGeometry(10.25, 10.25, 5.2, 56), plastic(0x23364f, 0.35)), lid = new THREE.Mesh(new THREE.CylinderGeometry(8.6, 8.6, 0.3, 48), new THREE.MeshStandardMaterial({ color: 0x6f7983, roughness: 0.55, metalness: 0.6 }));
      can.rotation.x = lid.rotation.x = Math.PI / 2;
      can.position.set(cx, cy, TOP + 2.8);
      lid.position.set(cx, cy, TOP + 5.45);
      g.add(can, lid, label("KAMCAP\n5.5V 0.68F\n+        −", 13, 9, TOP + 5.7, "#0b0d10"));
      return g;
    }
    case kinds.Cell: {
      const holder = new THREE.Mesh(new THREE.CylinderGeometry(11.5, 11.5, 2.4, 56), plastic(0x16181b, 0.5)), cell = new THREE.Mesh(new THREE.CylinderGeometry(10, 10, 3.2, 56), new THREE.MeshStandardMaterial({ color: 0x8d949b, roughness: 0.5, metalness: 0.7 }));
      holder.rotation.x = cell.rotation.x = Math.PI / 2;
      holder.position.set(cx, cy, TOP + 1.4);
      cell.position.set(cx, cy, TOP + 2.6);
      const clip = new THREE.Mesh(new THREE.BoxGeometry(5, 3.4, 0.5), metal(0xd8b25c));
      clip.position.set(cx + 8.6, cy, TOP + 4.4);
      g.add(holder, cell, clip, label("+\nCR2032  3V", 13, 7, TOP + 4.25, "#14171a"));
      return g;
    }
    case kinds.Cd4013: {
      const chip = new THREE.Mesh(new THREE.BoxGeometry(18.4, 6.5, 3.4), plastic(0x17191c, 0.5)), notch = new THREE.Mesh(new THREE.CylinderGeometry(0.9, 0.9, 0.2, 20), plastic(0x33373c));
      chip.position.set(cx, cy, TOP + 2.4);
      notch.rotation.x = Math.PI / 2;
      notch.position.set(cx - 8.4, cy, TOP + 4.1);
      g.add(chip, notch, label("CD4013BE", 12, 3, TOP + 4.14, "#c9cdd2"));
      for (const [hole] of p.pins) {
        const at = holeAt(hole), pin = new THREE.Mesh(new THREE.BoxGeometry(1.1, 0.35, 4.2), metal());
        pin.position.set(at.x, at.y, TOP + 0.6);
        g.add(pin);
      }
      return g;
    }
    case kinds.Bc337: {
      const d = new THREE.Shape();
      d.absarc(0, 0, 2.35, -0.6, Math.PI + 0.6, false);
      d.closePath();
      const body = new THREE.Mesh(new THREE.ExtrudeGeometry(d, { depth: 4.6, bevelEnabled: false, curveSegments: 24 }), plastic(0x18191b, 0.5));
      body.position.set(cx, cy, TOP + 2.2);
      g.add(body);
      for (const [hole] of p.pins) {
        const at = holeAt(hole), leg = new THREE.Mesh(new THREE.BoxGeometry(0.45, 0.4, 4.4), metal());
        leg.position.set(lerp(at.x, cx, 0.25), at.y, TOP + 0.6);
        g.add(leg);
      }
      return g;
    }
    default: // connectors
      for (const [hole] of p.pins) {
        const at = holeAt(hole), block = new THREE.Mesh(new THREE.BoxGeometry(2.46, 2.46, 2.5), plastic(0x202327, 0.6)), pin = new THREE.Mesh(new THREE.BoxGeometry(0.64, 0.64, 7.6), metal(0xe2b64d));
        block.position.set(at.x, at.y, TOP + 1.25);
        pin.position.set(at.x, at.y, TOP + 1.8);
        g.add(block, pin);
      }
      return g;
  }
}

function buildBoard(board, values) {
  const root = new THREE.Group();
  root.position.z = 6.4;
  const silk = under => textured(1000, 1400, (pen, W, H) => {
    pen.fillStyle = "#0f4c36";
    pen.fillRect(0, 0, W, H);
    const s = 20, x = c => W / 2 + (c - 8.5) * PITCH * s * (under ? -1 : 1), y = r => H / 2 - (11.5 - r) * PITCH * s;
    pen.fillStyle = "#e9f2ec";
    pen.textAlign = "center";
    pen.textBaseline = "middle";
    pen.font = "600 21px 'JetBrains Mono', monospace";
    for (let c = 0; c < 18; c++) pen.fillText(String(c + 1), x(c), 52);
    for (let r = 0; r < 24; r++) pen.fillText("ABCDEFGHIJKLMNOPQRSTUVWX"[r], under ? W - 28 : 28, y(r));
    if (under) return;
    pen.strokeStyle = "#e9f2ec88";
    pen.lineWidth = 2;
    pen.font = "600 17px 'JetBrains Mono', monospace";
    for (const p of board.parts) {
      const [c0, r0, c1, r1] = p.body;
      if (!p.round) pen.strokeRect(x(c0) - 20, y(r0 - 1) - 20, x(c1) - x(c0) + 40, y(r1 - 1) - y(r0 - 1) + 40);
    }
  });
  const edge = plastic(0x0c3a2a), top = new THREE.MeshStandardMaterial({ map: silk(false), roughness: 0.5 }), bottom = new THREE.MeshStandardMaterial({ map: silk(true), roughness: 0.5 });
  const slab = new THREE.Mesh(new THREE.BoxGeometry(50, 70, TOP * 2), [edge, edge, edge, edge, top, bottom]);
  slab.receiveShadow = true;
  root.add(slab);

  const ring = new THREE.InstancedMesh(new THREE.CylinderGeometry(0.92, 0.92, TOP * 2 + 0.24, 20).rotateX(Math.PI / 2), new THREE.MeshBasicMaterial({ toneMapped: false }), 432);
  const eye = new THREE.InstancedMesh(new THREE.CylinderGeometry(0.42, 0.42, TOP * 2 + 0.28, 12).rotateX(Math.PI / 2), new THREE.MeshBasicMaterial({ color: 0x0b0d0c }), 432);
  const place = new THREE.Matrix4();
  for (let h = 0; h < 432; h++) {
    place.setPosition(holeAt(h));
    ring.setMatrixAt(h, place);
    eye.setMatrixAt(h, place);
    ring.setColorAt(h, new THREE.Color(0xb98f3e));
  }
  root.add(ring, eye);

  const parts = board.parts.map((p, k) => {
    const g = new THREE.Group(), body = buildPart(p, values[k]);
    // Turning a part around happens about the middle of its body.
    const [c0, r0, c1, r1] = p.body, centre = new THREE.Vector3(((c0 + c1) / 2 - 8.5) * PITCH, (11.5 - ((r0 + r1) / 2 - 1)) * PITCH, 0);
    g.position.copy(centre);
    body.position.sub(centre);
    g.add(body);
    const paints = [];
    g.traverse(o => {
      if (!o.isMesh) return;
      o.castShadow = true;
      o.userData.part = k;
      if (o.material.emissive) paints.push({ m: o.material, own: o.material.color.clone() });
    });
    root.add(g);
    return { g, paints, box: new THREE.Box3().setFromObject(body) };
  });

  const wirePaint = [0xf2efe9, 0xd9d3c7, 0xe8a08c, 0x9fc3d8, 0xe6c36a];
  const copper = board.copper.map(([a, b, wire], k) => {
    const from = holeAt(a).setZ(-TOP - 0.35), to = holeAt(b).setZ(-TOP - 0.35), middle = from.clone().add(to).multiplyScalar(0.5);
    if (wire) middle.z -= 2.2 + (k % 5) * 0.7 + from.distanceTo(to) * 0.05, middle.x += (k % 3 - 1) * 1.6;
    const curve = wire ? new THREE.QuadraticBezierCurve3(from, middle, to) : new THREE.LineCurve3(from, to);
    const mesh = new THREE.Mesh(new THREE.TubeGeometry(curve, wire ? 26 : 1, wire ? 0.42 : 0.75, 8), wire ? plastic(wirePaint[k % 5], 0.6) : metal(0xb9bec4));
    mesh.castShadow = true;
    mesh.userData.copper = k;
    root.add(mesh);
    return { mesh, curve, length: curve.getLength(), own: mesh.material.color.clone() };
  });
  const flow = new THREE.InstancedMesh(new THREE.SphereGeometry(0.62, 10, 8), new THREE.MeshBasicMaterial({ toneMapped: false }), 900);
  flow.frustumCulled = false;
  flow.setColorAt(0, new THREE.Color());
  root.add(flow);
  const bridges = new THREE.Group(), frame = new THREE.LineSegments(new THREE.EdgesGeometry(new THREE.BoxGeometry(1, 1, 1)), new THREE.LineBasicMaterial({ color: PAPER, toneMapped: false }));
  frame.visible = false;
  root.add(bridges, frame);
  const smoke = new THREE.Group();
  root.add(smoke);
  return { root, slab, top, bottom, edge, ring, parts, copper, flow, bridges, frame, smoke, bridged: "" };
}

// ---------------------------------------------------------------- the radio wave
// The field of one antenna: a train of chirps leaves it while the packet lasts and weakens as the link budget says.
// Echoes from hills, trees and walls are added, so the picture shows real interference. Speed is slowed down and
// the length of the wave is stretched, otherwise nobody would see either.
const FIELD = `
uniform vec3 src; uniform vec3 ink; uniform float clock, lasting, pace, loud, sweeps; uniform sampler2D curve; uniform vec3 echoes[6];
float reaches(float way) { // 0 where the receiver cannot read the packet any more
  float margin = texture2D(curve, vec2(clamp(way / 256.0, 0.0, 1.0), 0.5)).r * 110.0 - 30.0;
  return smoothstep(-5.0, 4.0, margin) * (0.3 + 0.7 * clamp(margin / 60.0, 0.0, 1.0));
}
float ripple(float way) {
  float u = clock - way / pace;
  if (u < 0.0 || u > lasting) return 0.0;
  float saw = fract(u * sweeps), turns = pace / 8.0 * (u + 0.75 * (saw * saw - saw) / (2.0 * sweeps));
  return smoothstep(0.0, 0.05, u) * smoothstep(0.0, 0.05, lasting - u) * cos(6.28318 * turns);
}`;
export const airtime = (size, sf) => !sf ? 100 : (20.25 + 5 * Math.ceil(Math.max(0, 8 * size - 4 * sf + 44) / (4 * sf))) * 2 ** sf / 125; // ms

function buildMast() {
  const g = new THREE.Group(), steel = new THREE.MeshStandardMaterial({ color: 0x8b8f94, roughness: 0.45, metalness: 0.7 });
  const pole = new THREE.Mesh(new THREE.CylinderGeometry(0.55, 0.8, 1, 14).translate(0, 0.5, 0), steel), plate = new THREE.Mesh(new THREE.BoxGeometry(18, 0.9, 13), new THREE.MeshStandardMaterial({ color: 0x3a3d38, roughness: 0.8 }));
  const ropes = new THREE.LineSegments(new THREE.BufferGeometry().setAttribute("position", new THREE.BufferAttribute(new Float32Array(18), 3)), new THREE.LineBasicMaterial({ color: STONE, transparent: true, opacity: 0.6 }));
  pole.castShadow = plate.castShadow = plate.receiveShadow = true;
  g.add(pole, plate, ropes);
  return { g, stand(high) {
    g.visible = high > 0.3;
    pole.scale.y = Math.max(high, 0.01);
    plate.position.y = high - 0.45;
    const at = ropes.geometry.attributes.position;
    for (let k = 0; k < 3; k++) {
      const a = k * 2.094 + 0.6, r = 6 + high * 0.42;
      at.setXYZ(k * 2, 0, high * 0.86, 0);
      at.setXYZ(k * 2 + 1, Math.cos(a) * r, 0, Math.sin(a) * r);
    }
    at.needsUpdate = true;
  } };
}

// The radio block of the case with nothing but power: board E22, its cover and antenna. All of them share one look.
function buildPod(head, shared) {
  const root = new THREE.Group(), inner = new THREE.Group();
  shared.pieces ??= [...head.parts.filter(p => /^0[45]/.test(p.name)).map(p => [p.geometry, new THREE.MeshStandardMaterial({ color: rgb(p.color).multiplyScalar(1.6), roughness: 0.72 }), true]),
    ...head.solids.filter(s => s.group === "13" && !/Active/.test(s.body)).map(s => [solid(s), new THREE.MeshStandardMaterial({ color: rgb(s.color), roughness: 0.5, metalness: /Brass|Shield/.test(s.body) ? 0.8 : 0.05 }), false]).filter(([g]) => g)];
  for (const [geometry, material, shade] of shared.pieces) {
    const mesh = new THREE.Mesh(geometry, material);
    mesh.castShadow = shade;
    mesh.receiveShadow = true;
    inner.add(mesh);
  }
  const lamp = new THREE.Mesh(new THREE.SphereGeometry(2.6, 14, 10).translate(-25, 57, -20), new THREE.MeshBasicMaterial({ color: 0x5adc6e }));
  const touch = new THREE.Mesh(new THREE.BoxGeometry(46, 180, 34).translate(-25, 30, -12), new THREE.MeshBasicMaterial({ colorWrite: false, depthWrite: false })); // for the mouse
  const tip = new THREE.Object3D();
  tip.position.set(-25.2, 118, -13.8);
  inner.add(lamp, touch, tip);
  inner.position.set(-25 * SCALE, 0, -12 * SCALE); // the block sits left of the middle of the case, its back looks at us
  inner.rotation.y = Math.PI;
  inner.scale.setScalar(SCALE);
  root.add(inner);
  return { root, tip, lamp, touch, mast: null, floor: null };
}

// ---------------------------------------------------------------- relief
const rough = (x, z) => Math.sin(x * 0.031 + 1.3) * Math.cos(z * 0.043 - 0.4) * 0.62 + Math.sin(x * 0.071 + z * 0.053) * 0.3 + Math.sin(x * 0.017 - z * 0.092 + 2) * 0.28 + Math.sin(x * 0.16 + 1) * Math.sin(z * 0.14) * 0.09;
function heightOf(place, x, z, half) {
  const near = Math.min(Math.hypot(x + half, z), Math.hypot(x - half, z)), flat = THREE.MathUtils.smoothstep(near, 14, 40);
  if (place === 0) { // two summits with a valley between them
    const hill = s => 52 * Math.exp(-((x - s) ** 2 + (z * 1.05) ** 2) / 1500);
    return Math.max(hill(-half), hill(half)) + rough(x, z) * 9 * flat - 6 + 14 * THREE.MathUtils.smoothstep(Math.abs(z), 70, 150) * (0.6 + rough(x * 1.7, z) * 0.6);
  }
  return rough(x, z) * [0, 6, 8, 0.6][place] * flat * (0.8 + 0.7 * THREE.MathUtils.smoothstep(Math.abs(z), 40, 150));
}
export const span = metres => 36 + 25 * (Math.log10(clamp(metres, 0.1, 1e5)) + 1);

function buildRelief(scene, wave) {
  const plane = new THREE.PlaneGeometry(520, 340, 200, 130).rotateX(-Math.PI / 2);
  const tint = { low: { value: new THREE.Color() }, high: { value: new THREE.Color() }, line: { value: new THREE.Color() }, show: { value: 1 } };
  const material = new THREE.MeshStandardMaterial({ roughness: 0.95, transparent: true });
  material.onBeforeCompile = shader => {
    Object.assign(shader.uniforms, tint, wave);
    shader.vertexShader = shader.vertexShader.replace("#include <common>", "#include <common>\nvarying vec3 vPlace;").replace("#include <begin_vertex>", "#include <begin_vertex>\nvPlace = position;");
    shader.fragmentShader = shader.fragmentShader.replace("#include <common>", "#include <common>\nvarying vec3 vPlace; uniform vec3 low, high, line; uniform float show;" + FIELD)
      .replace("#include <color_fragment>", `
        diffuseColor.rgb = mix(low, high, smoothstep(-6.0, 40.0, vPlace.y));
        float level = vPlace.y / 1.6 + 0.37, thin = fwidth(level);
        float contour = 1.0 - smoothstep(0.0, 1.2, abs(fract(level - 0.5) - 0.5) / max(thin, 1e-4));
        float major = 1.0 - smoothstep(0.0, 1.7, abs(fract(level / 5.0 - 0.5) - 0.5) * 5.0 / max(thin, 1e-4));
        diffuseColor.rgb = mix(diffuseColor.rgb, line, max(contour * 0.22, major * 0.5) * (1.0 - smoothstep(0.35, 0.9, thin)) * smoothstep(0.0006, 0.004, thin));`)
      .replace("#include <opaque_fragment>", `
        if (loud > 0.0) {
          float way = distance(vPlace.xz, src.xz), sum = reaches(way) * ripple(way);
          for (int k = 0; k < 6; k++) {
            float back = distance(vPlace.xz, echoes[k].xy), whole = distance(echoes[k].xy, src.xz) + back;
            sum += echoes[k].z * reaches(whole) * ripple(whole) * 14.0 / (14.0 + back);
          }
          outgoingLight += ink * pow(max(sum, 0.0), 1.8) * loud * 0.55;
        }
        #include <opaque_fragment>
        gl_FragColor.a = show * (1.0 - smoothstep(0.5, 0.98, length(vPlace.xz / vec2(258.0, 168.0))));`);
  };
  const ground = new THREE.Mesh(plane, material);
  ground.receiveShadow = true;
  scene.add(ground);

  const random = dice(433);
  const scatter = (count, geometry, material, make) => {
    const mesh = new THREE.InstancedMesh(geometry, material, count);
    mesh.castShadow = mesh.receiveShadow = true;
    mesh.frustumCulled = false;
    mesh.userData.items = Array.from({ length: count }, make);
    mesh.userData.grown = 0;
    scene.add(mesh);
    return mesh;
  };
  const crown = (() => { // two cones and a trunk in one geometry
    const pieces = [new THREE.ConeGeometry(3.1, 7, 7).translate(0, 5.6, 0), new THREE.ConeGeometry(2.3, 6, 7).translate(0, 9.4, 0), new THREE.CylinderGeometry(0.45, 0.6, 3, 6).translate(0, 1.2, 0)].map(g => g.toNonIndexed());
    const g = new THREE.BufferGeometry();
    for (const name of ["position", "normal"]) {
      const all = pieces.map(p => p.attributes[name].array), out = new Float32Array(all.reduce((n, a) => n + a.length, 0));
      all.reduce((at, a) => (out.set(a, at), at + a.length), 0);
      g.setAttribute(name, new THREE.BufferAttribute(out, 3));
    }
    return g;
  })();
  const trees = scatter(760, crown, new THREE.MeshStandardMaterial({ color: 0x46533a, roughness: 0.9, flatShading: true }), () => {
    const big = 0.7 + random() * 0.75;
    return { x: (random() - 0.5) * 420, z: (random() - 0.5) * 230, turn: random() * 6, size: [big, big * (0.85 + random() * 0.4), big] };
  });
  const windows = textured(128, 256, (pen, W, H) => {
    pen.fillStyle = "#000";
    pen.fillRect(0, 0, W, H);
    const lit = dice(7);
    for (let y = 8; y < H; y += 20) for (let x = 8; x < W; x += 20) {
      pen.fillStyle = lit() < 0.24 ? "#ffb96a" : "#0d0e10";
      pen.fillRect(x, y, 10, 11);
    }
  });
  const walls = new THREE.MeshStandardMaterial({ color: 0x55534f, roughness: 0.85, emissive: 0xffffff, emissiveMap: windows, emissiveIntensity: 1.1 }), roof = new THREE.MeshStandardMaterial({ color: 0x4a4845, roughness: 0.9 });
  const houses = scatter(270, new THREE.BoxGeometry(1, 1, 1).translate(0, 0.5, 0), [walls, walls, roof, roof, walls, walls], (_, k) => {
    const column = k % 18, row = Math.floor(k / 18);
    return { x: (column - 8.5) * 23 + (random() - 0.5) * 3, z: (row - 7) * 17 - (row > 6 ? -9 : 9), turn: 0, size: [11 + random() * 6, row < 6 ? 9 + random() ** 2 * 34 : row < 8 ? 6 + random() * 8 : 3 + random() * 5, 8 + random() * 4] };
  });
  return { ground, tint, trees, houses, walls, roof, now: { place: -1, half: 0 }, heights: null };
}

// ---------------------------------------------------------------- everything together
export async function createStage(canvas, tags, board, values, screens, hooks) {
  const renderer = new THREE.WebGLRenderer({ canvas, antialias: true, powerPreference: "high-performance" });
  renderer.shadowMap.enabled = true;
  renderer.shadowMap.type = THREE.PCFSoftShadowMap;
  renderer.toneMapping = THREE.ACESFilmicToneMapping;
  renderer.toneMappingExposure = 1.12;
  const scene = new THREE.Scene();
  scene.background = textured(4, 512, (pen, W, H) => { // the glow behind the horizon
    const g = pen.createLinearGradient(0, 0, 0, H);
    for (const [at, c] of [[0, "#0c0d10"], [0.3, "#1b1e24"], [0.42, "#2a2c31"], [0.6, "#17191d"], [1, "#101114"]]) g.addColorStop(at, c);
    pen.fillStyle = g;
    pen.fillRect(0, 0, W, H);
  });
  const pmrem = new THREE.PMREMGenerator(renderer);
  scene.environment = pmrem.fromScene(new RoomEnvironment(), 0.04).texture;
  scene.environmentIntensity = 0.55;
  const camera = new THREE.PerspectiveCamera(32, 1, 0.5, 1500), orbit = new OrbitControls(camera, canvas);
  orbit.enableDamping = true;
  orbit.maxDistance = 520;
  orbit.zoomToCursor = true;
  const sun = new THREE.DirectionalLight(0xfff0dc, 2.6);
  sun.castShadow = true;
  sun.shadow.mapSize.set(2048, 2048);
  sun.shadow.bias = -0.0006;
  sun.shadow.normalBias = 0.05;
  const glare = { far: 2.6, near: 1.5 };
  const rim = new THREE.DirectionalLight(0x9db4d8, 0.9);
  scene.add(sun, sun.target, rim, rim.target);

  const strength = new THREE.DataTexture(new Uint8Array(256 * 4).fill(255), 256, 1);
  strength.minFilter = strength.magFilter = THREE.LinearFilter;
  const wave = { src: { value: new THREE.Vector3() }, ink: { value: new THREE.Color(RED) }, clock: { value: 0 }, lasting: { value: 1 }, pace: { value: 80 }, loud: { value: 0 }, sweeps: { value: 3 },
    curve: { value: strength }, echoes: { value: Array.from({ length: 6 }, () => new THREE.Vector3()) }, ground: { value: 0 } };
  const relief = buildRelief(scene, wave), head = await loadCase();
  const radios = screens.map(s => buildRadio(head, s));
  radios.forEach((r, k) => {
    r.root.userData.radio = k;
    r.mast = buildMast();
    scene.add(r.root, r.mast.g);
  });
  const card = buildBoard(board, values);
  radios[0].root.add(card.root);
  const pods = [], look = {};
  const standing = () => state?.stations.length ?? 0;
  const wide = () => Math.max(span(state.distance), standing() ? (standing() + 1) * 18 : 0); // room for every pod
  const spotOf = (k, n = standing()) => ({ x: lerp(-pose.half, pose.half, (k + 1) / (n + 1)), z: n < 2 ? -5 : k % 2 ? 7 : -7 });
  function raisePods() {
    while (pods.length < standing()) {
      const pod = buildPod(head, look), k = pods.push(pod);
      pod.touch.userData.station = k;
      pod.mast = buildMast();
      pod.label = tag("who");
      scene.add(pod.root, pod.mast.g);
    }
  }
  const source = place => place > 2 ? pods[place - 3] : radios[place - 1];

  // Snow and interference are points in a box.
  const cloud = (count, color, size) => {
    const g = new THREE.BufferGeometry(), at = new Float32Array(count * 3), random = dice(count);
    for (let k = 0; k < count; k++) at.set([(random() - 0.5) * 420, random() * 110, (random() - 0.5) * 240], k * 3);
    g.setAttribute("position", new THREE.BufferAttribute(at, 3));
    const points = new THREE.Points(g, new THREE.PointsMaterial({ color, size, transparent: true, opacity: 0, depthWrite: false }));
    points.frustumCulled = false;
    scene.add(points);
    return points;
  };
  const snow = cloud(2200, 0xffffff, 0.9), noise = cloud(900, RED, 1.5);

  // ---- link between the antennas
  const beam = new THREE.Mesh(new THREE.CylinderGeometry(0.32, 0.32, 1, 10), new THREE.MeshBasicMaterial({ color: RED, transparent: true, depthWrite: false }));
  beam.visible = false;
  scene.add(beam);
  const link = new THREE.Mesh(new THREE.BufferGeometry(), new THREE.ShaderMaterial({
    transparent: true, depthWrite: false, uniforms: { paint: { value: new THREE.Color(PAPER) }, time: { value: 0 } },
    vertexShader: "varying vec2 vUv; void main(){ vUv = uv; gl_Position = projectionMatrix * modelViewMatrix * vec4(position, 1.0); }",
    fragmentShader: "varying vec2 vUv; uniform vec3 paint; uniform float time; void main(){ float dash = step(0.5, fract(vUv.x * 60.0)); gl_FragColor = vec4(paint, 0.55 * dash); }"
  }));
  link.frustumCulled = false;
  scene.add(link);
  let route = null;
  const cut = new THREE.Mesh(new THREE.PlaneGeometry(520, 130).translate(0, 57, 0), new THREE.ShaderMaterial({
    transparent: true, depthWrite: false, side: THREE.DoubleSide, blending: THREE.AdditiveBlending, uniforms: wave,
    vertexShader: "varying vec3 at; void main(){ at = position; gl_Position = projectionMatrix * modelViewMatrix * vec4(position, 1.0); }",
    // The antenna sends nothing straight up; the ground returns the wave upside down.
    fragmentShader: `varying vec3 at; uniform float ground; ${FIELD}
      void main() {
        vec2 a = at.xy - src.xy, b = vec2(a.x, at.y - (2.0 * ground - src.y));
        float far = length(a), low = length(b), flat_way = abs(a.x);
        float sum = reaches(flat_way) * (pow(abs(a.x) / max(far, 0.01), 1.4) * ripple(far) - 0.75 * pow(abs(b.x) / max(low, 0.01), 1.4) * ripple(low));
        float edge = smoothstep(120.0, 70.0, at.y) * smoothstep(255.0, 170.0, abs(at.x));
        gl_FragColor = vec4(ink, pow(max(sum, 0.0), 1.5) * loud * edge * 0.5);
      }`
  }));
  cut.renderOrder = 3;
  cut.frustumCulled = false;
  scene.add(cut);
  const waves = [];
  const flags = ["SF7", "SF9"].map(() => {
    const g = new THREE.Group(), pole = new THREE.Mesh(new THREE.CylinderGeometry(0.22, 0.22, 20, 8).translate(0, 10, 0), new THREE.MeshBasicMaterial({ color: STONE }));
    const arc = new THREE.Mesh(new THREE.RingGeometry(1, 1.012, 128, 1, -0.55, 1.1).rotateX(-Math.PI / 2), new THREE.MeshBasicMaterial({ color: STONE, transparent: true, opacity: 0.5, side: THREE.DoubleSide, depthWrite: false }));
    g.add(pole);
    scene.add(g, arc);
    return { g, arc };
  });

  const tag = name => {
    const node = document.createElement("div");
    node.className = "tag " + name;
    tags.append(node);
    return node;
  };
  const labels = { link: tag("link"), near: tag("flag"), far: tag("flag"), one: tag("who"), two: tag("who") };

  // ---- what is shown
  let state = null, shown = 1, view = "place", mode = "volt", under = false, picked = null, take = 0;
  const pose = { half: 53, raise: 0, open: 0, lift: 0, land: 1, cold: 0, hot: 0, noise: 0 }, target = { ...pose };
  let walked = "", lastPacket = null, flight = null, framed = "", edges = { left: 0, right: 0 };
  let parted = 0; // the way to the board: 0 the case comes apart, 1 all of it goes up, 2 the camera flies to the board
  const heights = place => (x, z) => heightOf(place, x, z, pose.half);

  function shot() {
    const r = radios[shown - 1].root, wide = camera.aspect < 1 ? 1.7 : 1;
    r.updateWorldMatrix(true, false);
    if (view === "place") {
      // Far enough for both radios to fit between the panels.
      const free = hooks.free(), narrow = Math.tan(THREE.MathUtils.degToRad(camera.fov / 2)), across = Math.max(0.3, 1 - (free.left + free.right) / width), tall = Math.max(0.3, 1 - (free.top + free.bottom) / height);
      const away = Math.max((pose.half + 21) / (narrow * camera.aspect * across), (23 + pose.raise / 2) / (narrow * tall)) * 1.04, floor = ((radios[0].floor ?? 0) + (radios[1].floor ?? 0)) / 2;
      const look = new THREE.Vector3(0, floor + 15 + pose.raise / 2, 0);
      return { eye: new THREE.Vector3(-0.1, state?.place === 3 ? 0.36 : 0.24, 1).normalize().multiplyScalar(away).add(look), look };
    }
    // The same subject needs more distance when the panels leave less height or width.
    const gap = hooks.free(), room = Math.min((1 - (gap.top + gap.bottom) / height) / (view === "board" ? 0.69 : 0.78), (1 - (gap.left + gap.right) / width) * camera.aspect / 1.02);
    const at = (x, y, z) => r.localToWorld(new THREE.Vector3(x, y, z)), fit = pose => ({ look: pose.look, eye: pose.eye.sub(pose.look).multiplyScalar(Math.max(1, 1 / room)).add(pose.look) });
    return fit(near_shot(at, wide));
  }
  function near_shot(at, wide) {
    if (view === "radio" || parted < 2) return take > 0.5 || view === "board" ? { eye: at(470 * wide, 170 * wide, 430 * wide), look: at(0, 4, 14) } : { eye: at(52 * wide, 58 * wide, 446 * wide), look: at(-6, 22, 0) };
    return under ? { eye: at(-14, -26 * wide, -172 * wide), look: at(0, 0, 6) } : { eye: at(14, -56 * wide, 166 * wide), look: at(0, 0, 6) };
  }
  function fly(seconds = 1.5) {
    const to = shot();
    if (calm) seconds = 0.001;
    flight = { from: camera.position.clone(), look: orbit.target.clone(), to, seconds, t: 0 };
  }
  orbit.addEventListener("start", () => { flight = null; });

  // ---- picking
  const ray = new THREE.Raycaster(), mouse = new THREE.Vector2();
  function under_pointer(e) {
    const box = canvas.getBoundingClientRect();
    mouse.set((e.clientX - box.left) / box.width * 2 - 1, 1 - (e.clientY - box.top) / box.height * 2);
    ray.setFromCamera(mouse, camera);
    if (view === "board") {
      for (const hit of ray.intersectObjects([card.ring, ...card.parts.filter((_, k) => state.parts[k][0]).map(p => p.g), ...card.copper.map(c => c.mesh), ...card.bridges.children, card.slab], true)) {
        const o = hit.object;
        if (o === card.ring) return { hole: hit.instanceId };
        if (o === card.slab) return null;
        if (o.userData.part !== undefined) return { part: o.userData.part };
        if (o.userData.copper !== undefined) return { copper: o.userData.copper };
        if (o.userData.bridge) return { bridge: o.userData.bridge };
      }
      return null;
    }
    const hit = ray.intersectObjects(radios.map(r => r.root), true).find(h => h.object.visible && h.object.material.opacity > 0.3);
    const pod = view === "place" ? ray.intersectObjects(pods.slice(0, standing()).map(p => p.touch))[0] : null;
    if (pod && (!hit || pod.distance < hit.distance)) return { station: pod.object.userData.station };
    if (!hit) return null;
    let o = hit.object;
    while (o.parent && o.userData.radio === undefined) o = o.parent;
    let p = hit.object; // the board inside the open case names its own parts
    while (p.parent && p !== card.root && p.userData.part === undefined && p.userData.copper === undefined) p = p.parent;
    const inside = p === card.root || p.userData.part !== undefined || p.userData.copper !== undefined;
    return { radio: o.userData.radio + 1, key: hit.object.userData.key, body: hit.object.userData.body, ...(inside && { board: true, part: p.userData.part, copper: p.userData.copper }) };
  }
  let press = null, hover = 0;
  canvas.addEventListener("pointerdown", e => {
    const hit = under_pointer(e);
    press = { x: e.clientX, y: e.clientY, hit };
    if (hit?.key === "06" || hit?.key === "7B") { orbit.enabled = false; hooks.key(hit.radio, hit.key === "06" ? "knob" : "panic", true); }
  });
  addEventListener("pointerup", e => {
    if (!press) return;
    const { hit, x, y } = press;
    press = null;
    orbit.enabled = true;
    if (hit?.key === "06" || hit?.key === "7B") return hooks.key(hit.radio, hit.key === "06" ? "knob" : "panic", false);
    if (hit && Math.hypot(e.clientX - x, e.clientY - y) < 5) hooks.pick(hit);
  });
  canvas.addEventListener("wheel", e => {
    if (view === "board") return;
    const hit = under_pointer(e);
    if (hit?.key !== "06") return;
    e.preventDefault();
    e.stopImmediatePropagation();
    hooks.turn(hit.radio, Math.sign(e.deltaY));
  }, { passive: false, capture: true });
  canvas.addEventListener("pointermove", e => {
    if (e.buttons || performance.now() - hover < 60) return;
    hover = performance.now();
    const hit = state ? under_pointer(e) : null;
    canvas.style.cursor = hit ? "pointer" : "grab";
    hooks.hover(hit, e.clientX, e.clientY);
  });
  canvas.addEventListener("pointerleave", () => hooks.hover(null));

  // ---- slow things: the relief, positions of trees and houses
  const matrix = new THREE.Matrix4(), turn = new THREE.Quaternion(), up = new THREE.Vector3(0, 1, 0), scratch = new THREE.Color();
  let morph = null;
  function reshape(dt) {
    const place = state?.place ?? 1, moved = Math.abs(pose.half - relief.now.half) > 0.02 || relief.now.count !== standing();
    if (place !== relief.now.place) {
      morph = { from: relief.heights ? relief.heights.slice() : null, t: relief.heights ? 0 : 1 };
      relief.now.place = place;
    } else if (!moved && !morph) return;
    if (morph) morph.t = Math.min(1, morph.t + dt / (calm ? 0.01 : 1.1));
    const at = relief.ground.geometry.attributes.position, n = at.count, f = heights(place), part = morph ? ease(morph.t) : 1;
    relief.heights ??= new Float32Array(n);
    for (let k = 0; k < n; k++) {
      const h = f(at.getX(k), at.getZ(k)), y = morph?.from ? lerp(morph.from[k], h, part) : h;
      relief.heights[k] = y;
      at.setY(k, y);
    }
    at.needsUpdate = true;
    relief.ground.geometry.computeVertexNormals();
    radios.forEach((r, k) => {
      const x = (k ? 1 : -1) * pose.half, from = r.floor ?? f(x, 0);
      r.floor = lerp(from, f(x, 0), morph ? 0.18 : 1);
    });
    raisePods();
    relief.now.count = standing();
    const spots = Array.from({ length: standing() }, (_, k) => spotOf(k));
    spots.forEach(({ x, z }, k) => { pods[k].floor = lerp(pods[k].floor ?? f(x, z), f(x, z), morph ? 0.18 : 1); });
    for (const mesh of [relief.trees, relief.houses]) {
      mesh.userData.items.forEach((o, k) => {
        const near = Math.min(Math.hypot(o.x + pose.half, o.z - 8), Math.hypot(o.x - pose.half, o.z - 8)) < 30 || spots.some(s => Math.abs(o.x - s.x) < 11 && o.z - s.z > -10 && o.z - s.z < 34);
        matrix.compose(new THREE.Vector3(o.x, f(o.x, o.z) - 0.4, o.z), turn.setFromAxisAngle(up, o.turn), new THREE.Vector3(...o.size).multiplyScalar(near ? 0.0001 : 1));
        mesh.setMatrixAt(k, matrix);
      });
      mesh.instanceMatrix.needsUpdate = true;
    }
    relief.now.half = pose.half;
    const inside = o => Math.abs(o.x) < pose.half + 30 && Math.abs(o.z) < 80 && Math.min(Math.hypot(o.x + pose.half, o.z), Math.hypot(o.x - pose.half, o.z)) > 30;
    const mirrors = place === 3 ? relief.houses.userData.items.filter(inside).sort((a, b) => b.size[1] - a.size[1]).filter((_, k) => k % 3 === 0) : place === 2 ? relief.trees.userData.items.filter(inside).filter((_, k) => k % 17 === 0)
      : place === 0 ? [{ x: -pose.half * 0.2, z: -96 }, { x: pose.half * 0.5, z: 92 }] : [{ x: 30, z: -78 }, { x: -60, z: 70 }];
    wave.echoes.value.forEach((e, k) => mirrors[k] ? e.set(mirrors[k].x, mirrors[k].z, [0.35, 0.22, 0.4, 0.75][place]) : e.set(0, 0, 0));
    if (morph?.t >= 1) {
      morph = null;
      radios.forEach((r, k) => { r.floor = f((k ? 1 : -1) * pose.half, 0); });
      spots.forEach(({ x, z }, k) => { pods[k].floor = f(x, z); });
    }
    route = null;
  }

  function relink() {
    const known = state.way.length > (state.margin > 0 ? 1 : 2) && [state.way[0], state.way.at(-1)].every(p => p < 3) && state.way.every(p => p < 3 || state.stations[p - 3]?.[0]);
    const all = state.stations.map((s, k) => s[0] ? k + 3 : 0).filter(Boolean), places = !standing() || state.margin > 0 && !known ? [1, 2] : known ? state.way : [1, ...all, 2];
    const points = places.map(p => source(p).tip.getWorldPosition(new THREE.Vector3()));
    route = points.length === 2 ? new THREE.LineCurve3(...points) : new THREE.CatmullRomCurve3(points, false, "catmullrom", 0);
    link.geometry.dispose();
    link.geometry = new THREE.TubeGeometry(route, points.length === 2 ? 1 : points.length * 8, 0.16, 6);
  }

  // Every packet of the firmware becomes one wave.
  const nearby = new THREE.DataTexture(new Uint8Array(256 * 4).map((_, k) => { // margin of ESP-NOW against -45 dBm
    const metres = 10 ** (clamp((Math.floor(k / 4) - 36) / 25, 0, 6) - 1);
    return clamp((-5 - 20 * Math.log10(metres) + 30) / 110, 0, 1) * 255;
  }), 256, 1);
  nearby.minFilter = nearby.magFilter = THREE.LinearFilter;
  nearby.needsUpdate = true;
  const packetPaint = { 0xe1: RED, 0xe2: PAPER, 0xe3: AMBER, 0xe7: 0xff2a00, 0xed: 0x5adc8a, 0xef: 0xb48cff };
  function emit([, from, sf, kind, size, rssi, , lost, , to, hops, dbm, read]) {
    if (view !== "place" || kind === 0xec) return; // "got it" of the neighbours is only in the log
    const many = standing() > 0;
    // Slowed down waves must not lag behind the talk: a new text or another business ends those before it.
    if (!hops && kind !== 0xe2 && (kind === 0xe1 || kind === 0xe7 || waves[0]?.kind !== kind)) waves.length = 0;
    if (waves.length > (many ? 60 : sf ? 3 : 1)) return;
    waves.push({ kind, from, to, read, lost, rssi, sf, many, quiet: dbm < 10 && sf, paint: packetPaint[kind] ?? STONE, lasting: clamp(airtime(size, sf) * 0.008, 0.8, 2.6) * (many ? 0.4 : 1), t: 0 });
  }
  // One frequency for both: the answer starts when the message has been read.
  function propagate(dt) {
    const w = waves[0];
    wave.loud.value = 0;
    if (!w) return;
    const sender = source(w.from);
    beam.visible = false;
    if (view !== "place" || !sender) return void (waves.length = 0);
    w.t += dt * (waves.length > 8 ? 1.7 : 1);
    const ends = (w.to ? [w.to] : w.read).filter(source), far = Math.max(12, ...ends.map(p => Math.abs(source(p).root.position.x - sender.root.position.x)));
    const across = w.many ? 1.15 * far / (pose.half * 2) : 1.15, whole = w.lasting + across;
    sender.tip.getWorldPosition(wave.src.value);
    if (w.many && w.to && ends.length) { // the packet names the next one on its way
      const a = wave.src.value, b = source(w.to).tip.getWorldPosition(new THREE.Vector3()), part = clamp(w.t / whole, 0, 1);
      spot.copy(b).sub(a);
      beam.quaternion.setFromUnitVectors(up, spot.clone().normalize());
      beam.scale.set(1, Math.max(spot.length() * part, 0.01), 1);
      beam.position.copy(a).addScaledVector(spot, part / 2);
      beam.material.color.set(w.paint);
      beam.material.opacity = w.lost ? 0.35 : 0.95;
      beam.visible = true;
    }
    wave.ink.value.set(w.sf ? w.paint : 0x5fc9ff);
    wave.curve.value = w.sf ? strength : nearby;
    wave.clock.value = w.t;
    wave.lasting.value = w.lasting;
    wave.pace.value = pose.half * 2 / 1.15;
    wave.sweeps.value = w.sf === 9 ? 1.4 : w.sf ? 3 : 0.01; // ESP-NOW has no chirps
    wave.ground.value = sender.floor ?? 0;
    const tail = w.many && waves.length > 1 ? 0.1 : waves.length > 1 ? 0.25 : 1.1;
    wave.loud.value = clamp((whole + tail - w.t) / 0.25, 0, 1) * (w.quiet ? 0.55 : 1);
    if (w.t >= whole && !w.told) for (const p of (w.told = true, ends)) told[p - 1] = { until: time + 2.4, text: w.lost ? w.sf ? "не разобрала" : "слишком далеко" : `приняла, ${String(Math.round(w.rssi)).replace("-", "−")} дБм`, bad: w.lost };
    if (w.t > whole + tail) waves.shift(), beam.visible = false;
  }
  const told = [];

  const blue = new THREE.Color(0x1d5fa8), warm = new THREE.Color(0xf0a93a), glow = new THREE.Color(0xff4a22);
  const heatPaint = c => c < 60 ? scratch.copy(blue).lerp(warm, clamp((c - 20) / 40, 0, 1)) : scratch.copy(warm).lerp(glow, clamp((c - 60) / 80, 0, 1));
  const puff = textured(64, 64, pen => {
    const g = pen.createRadialGradient(32, 32, 2, 32, 32, 32);
    g.addColorStop(0, "rgba(210,205,196,.55)");
    g.addColorStop(1, "rgba(210,205,196,0)");
    pen.fillStyle = g;
    pen.fillRect(0, 0, 64, 64);
  });

  function paintBoard() {
    const { holes, parts, copper, shorts } = state, celsius = state.radios[shown - 1].celsius;
    holes.forEach((v, h) => card.ring.setColorAt(h, scratch.set(mode === "volt" || v == null ? hooks.colour(v) : "#8a6b2e")));
    card.ring.instanceColor.needsUpdate = true;
    parts.forEach(([present, reversed, , , , , hot, burnt, limit], k) => {
      const p = card.parts[k];
      p.g.visible = present;
      p.turned = reversed ? Math.PI : 0;
      p.smoking = present && (burnt || hot > limit);
      for (const { m, own } of p.paints) {
        m.color.copy(own);
        if (burnt) m.color.multiplyScalar(0.12);
        if (mode === "heat") m.color.copy(heatPaint(hot)), m.emissive.copy(m.color), m.emissiveIntensity = 0.28, m.color.multiplyScalar(0.55);
        else if (hot > limit && !burnt) m.emissive.copy(glow), m.emissiveIntensity = clamp((hot - limit) / 60, 0.2, 1);
        else m.emissiveIntensity = 0;
      }
    });
    copper.forEach((amp, k) => {
      const { mesh, own } = card.copper[k], cut = amp === null, m = mesh.material;
      m.transparent = cut;
      m.opacity = cut ? 0.22 : 1;
      m.color.copy(cut ? glow : mode === "volt" && !board.copper[k][2] ? scratch.set(hooks.colour(holes[board.copper[k][0]])) : own);
      m.metalness = mode === "volt" ? 0.2 : board.copper[k][2] ? 0 : 0.9;
    });
    const see = mode === "amp" ? 0.42 : 1;
    for (const m of [card.top, card.bottom, card.edge]) m.transparent = see < 1, m.opacity = see, m.depthWrite = see === 1;
    if (card.bridged !== JSON.stringify(shorts)) {
      card.bridged = JSON.stringify(shorts);
      card.bridges.clear();
      for (const [a, b] of shorts) {
        const curve = new THREE.LineCurve3(holeAt(a).setZ(-TOP - 0.5), holeAt(b).setZ(-TOP - 0.5));
        for (const z of [0, TOP * 2 + 1]) {
          const mesh = new THREE.Mesh(new THREE.TubeGeometry(curve, 1, 0.95, 10), new THREE.MeshStandardMaterial({ color: RED, emissive: RED, emissiveIntensity: 0.7, roughness: 0.4 }));
          mesh.position.z = z;
          mesh.userData.bridge = [a, b];
          card.bridges.add(mesh);
        }
      }
    }
    const box = picked?.part !== undefined ? card.parts[picked.part].box : picked?.copper !== undefined ? new THREE.Box3().setFromObject(card.copper[picked.copper].mesh, true).applyMatrix4(card.root.matrixWorld.clone().invert()) : null;
    card.frame.visible = !!box;
    if (box) {
      box.getCenter(card.frame.position);
      const local = picked.part !== undefined ? card.parts[picked.part].g.position : new THREE.Vector3();
      card.frame.position.add(local);
      box.getSize(card.frame.scale).addScalar(1.2);
    }
  }

  function moveBoard(time, dt) {
    let n = 0;
    if (mode !== "heat") {
      state.copper.forEach((amp, k) => {
        if (!amp || Math.abs(amp) < 2e-5) return;
        const { curve, length } = card.copper[k], count = Math.max(1, Math.round(length / 5)), power = clamp(Math.log10(Math.abs(amp) / 1e-5) / 5, 0.05, 1);
        for (let i = 0; i < count && n < 900; i++) {
          let t = (time * power * 9 / length + i / count) % 1;
          if (amp < 0) t = 1 - t;
          const p = curve.getPoint(t), size = 0.5 + power * 0.9;
          matrix.makeScale(size, size, size).setPosition(p.x, p.y, p.z - (board.copper[k][2] ? 0 : 0.45));
          card.flow.setMatrixAt(n, matrix);
          card.flow.setColorAt(n++, scratch.set(AMBER).lerp(glow, clamp((power - 0.6) * 2.5, 0, 1)));
        }
      });
    }
    card.flow.count = n;
    card.flow.instanceMatrix.needsUpdate = true;
    card.flow.instanceColor.needsUpdate = true;
    card.parts.forEach(p => {
      p.g.rotation.z = lerp(p.g.rotation.z, p.turned ?? 0, 1 - Math.exp(-dt * 9));
      if (!p.smoking || Math.random() > dt * 9) return;
      const s = new THREE.Sprite(new THREE.SpriteMaterial({ map: puff, transparent: true, depthWrite: false }));
      s.position.copy(p.g.position).add(new THREE.Vector3((Math.random() - 0.5) * 2, 0, 4));
      s.userData.age = 0;
      card.smoke.add(s);
    });
    for (const s of [...card.smoke.children]) {
      s.userData.age += dt;
      s.position.z += dt * 9;
      s.position.y += dt * 4;
      s.scale.setScalar(3 + s.userData.age * 9);
      s.material.opacity = 1 - s.userData.age / 1.6;
      if (s.userData.age > 1.6) s.material.dispose(), s.removeFromParent();
    }
  }

  const spot = new THREE.Vector3();
  function pin(node, position, on, half = 0) {
    spot.copy(position).project(camera);
    const edge = width - edges.right, x = Math.max((spot.x + 1) / 2 * width, half && edges.left + half), show = on && spot.z < 1 && x < edge;
    node.style.visibility = show ? "visible" : "hidden";
    if (show) node.style.transform = `translate(${Math.min(x, edge - half).toFixed(1)}px, ${((1 - spot.y) / 2 * canvas.clientHeight).toFixed(1)}px) translate(-50%, -100%)`;
  }

  // ---- one frame
  const clock = new THREE.Clock();
  let time = 0, width = 0, height = 0, drawn = 0;
  function frame(at = 0) {
    requestAnimationFrame(frame);
    // A still picture at 240 Hz would only heat the video card, but the camera and the case move at the full rate.
    if (at - drawn < 1000 / 60 - 2 && !flight && Object.keys(pose).every(k => Math.abs(target[k] - pose[k]) < 0.004)) return;
    drawn = at;
    const dt = Math.min(clock.getDelta(), 0.05);
    if (!state || document.hidden) return;
    time += dt;
    if (canvas.clientWidth !== width || canvas.clientHeight !== height) {
      width = canvas.clientWidth;
      height = canvas.clientHeight;
      renderer.setPixelRatio(Math.min(devicePixelRatio, 1.75));
      renderer.setSize(width, height, false);
      camera.aspect = width / height;
      // The panel on the right covers a part of the stage: the subject moves to the free middle.
      const free = hooks.free();
      camera.setViewOffset(width, height, (free.right - free.left) / 2, (free.bottom - free.top) / 2, width, height);
      camera.updateProjectionMatrix();
      edges = free;
      if (!flight) fly(0.6);
    }
    target.half = wide() / 2;
    target.raise = 26 * Math.log10(Math.max(1, state.height / 1.5));
    target.land = view === "place" ? 1 : 0;
    if (view === "board" && !parted && pose.open > 0.95 && !flight) parted = 1;
    if (view === "board" && parted === 1 && pose.lift > 0.45) parted = 2, fly(1.6);
    target.open = view === "board" || pose.lift > 0.1 ? 1 : view === "place" ? 0 : take;
    target.lift = view === "board" && parted ? 1 : 0;
    const celsius = state.radios[shown - 1].celsius;
    target.cold = clamp((1 - celsius) / 14, 0, 1);
    target.hot = clamp((celsius - 32) / 25, 0, 1);
    target.noise = state.noise / 40;
    for (const k of Object.keys(pose)) {
      const soft = 1 - Math.exp(-dt * (k === "half" ? 5 : k === "land" ? 4 : 3.4));
      pose[k] = Math.abs(target[k] - pose[k]) < 1e-3 ? target[k] : lerp(pose[k], target[k], calm ? 1 : soft);
    }
    reshape(dt);

    relief.tint.low.value.set(0x34382c).lerp(scratch.set(0x7f8a93), pose.cold).lerp(scratch.set(0x8a6a3c), pose.hot);
    relief.tint.high.value.set(0x6b6654).lerp(scratch.set(0xb4bdc4), pose.cold).lerp(scratch.set(0xc39a5a), pose.hot);
    if (state.place === 3) relief.tint.low.value.lerp(scratch.set(0x2a2c30), 0.75);
    relief.tint.line.value.set(STONE).lerp(scratch.set(0x4a545e), pose.cold);
    relief.trees.material.color.set(0x46533a).lerp(scratch.set(0x98a5a8), pose.cold * 0.75).lerp(scratch.set(0x7a7440), pose.hot * 0.6);
    relief.roof.color.set(0x4a4845).lerp(scratch.set(0xb9c2c9), pose.cold);
    for (const [mesh, on] of [[relief.trees, state.place === 2], [relief.houses, state.place === 3]]) {
      const g = mesh.userData.grown = lerp(mesh.userData.grown, on ? pose.land : 0, 1 - Math.exp(-dt * 4));
      mesh.visible = g > 0.01;
      mesh.scale.y = g;
    }

    radios.forEach((r, k) => {
      const mine = k === shown - 1, side = k ? 1 : -1;
      r.root.position.set(side * pose.half, (r.floor ?? 0) + FOOT * SCALE + pose.raise, 0);
      r.mast.g.position.set(side * pose.half, r.floor ?? 0, 0);
      r.mast.stand(pose.raise);
      r.root.rotation.y = -side * 0.42 * pose.land;
      r.root.visible = view === "place" || mine || pose.land > 0.05;
      const open = mine ? pose.open : 0, lift = mine ? pose.lift : 0;
      for (const m of r.modules) {
        m.mesh.position.copy(m.way).multiplyScalar(ease(open));
        m.mesh.position.y += 480 * lift * lift;
        m.mesh.visible = lift < 0.97;
        m.mesh.castShadow = !m.mesh.material.isMeshPhysicalMaterial && lift < 0.4;
      }
      const u = state.radios[k];
      r.turn = lerp(r.turn, hooks.angle(k + 1), 1 - Math.exp(-dt * 16));
      r.knob.mesh.position.add(spot.set(18.5, -22, 0)).sub(spot.clone().applyAxisAngle(new THREE.Vector3(0, 0, 1), r.turn));
      r.knob.mesh.rotation.z = r.turn;
      if (hooks.held(k + 1, "knob")) r.knob.mesh.position.z -= 1.4;
      if (u.panic) r.button.mesh.position.z -= 1.4;
      // The cover turns about the pin of its hinge, y -13.4 and z 25.6 mm.
      r.lid = lerp(r.lid, hooks.lid(k + 1) ? -2.0 : 0, 1 - Math.exp(-dt * 9));
      r.pocket.visible = r.lid < -1;
      const c = Math.cos(r.lid), n = Math.sin(r.lid);
      r.cover.mesh.rotation.x = r.lid;
      r.cover.mesh.position.add(spot.set(0, -13.4 - (-13.4 * c - 25.62 * n), 25.62 - (-13.4 * n + 25.62 * c)));
      if (u.shakes && !calm) r.root.position.x += Math.sin(time * 190) * 0.05;
      r.root.updateMatrixWorld(true);
    });
    pods.forEach((p, k) => {
      const on = k < standing() && (view === "place" || pose.land > 0.05), { x, z } = spotOf(Math.min(k, standing() - 1));
      p.root.visible = on;
      p.mast.g.visible = false;
      if (!on) return p.label.style.visibility = "hidden";
      p.root.position.set(x, (p.floor ?? 0) + 58 * SCALE + pose.raise, z);
      p.mast.g.position.set(x, p.floor ?? 0, z);
      p.mast.stand(pose.raise);
      p.root.updateMatrixWorld(true);
      const [works] = state.stations[k], now = told[k + 2]?.until > time ? told[k + 2] : null;
      p.lamp.material.color.set(works ? 0x5adc6e : 0x401512);
      const text = works ? String(k + 1) : `${k + 1} выкл.`;
      if (p.label.textContent !== text) p.label.textContent = text;
      p.label.classList.toggle("bad", !works || !!now?.bad);
      p.label.classList.toggle("good", works && !!now && !now.bad);
    });
    card.root.visible = pose.open > 0.02;
    if (card.root.parent !== radios[shown - 1].root) radios[shown - 1].root.add(card.root);

    if (!route || Math.abs(pose.half - target.half) > 0.01 || Math.abs(pose.raise - target.raise) > 0.01 || morph) relink();
    link.visible = pose.land > 0.6;
    link.material.uniforms.time.value = calm ? 0 : time;
    const room = standing() ? state.paceMargin : state.margin;
    link.material.uniforms.paint.value.set(room > 6 ? PAPER : room > 0 ? AMBER : RED);
    flags.forEach(({ g, arc }, k) => {
      const x = -pose.half + (standing() ? state.reach[k] / state.distance * pose.half * 2 : span(state.reach[k])), on = pose.land > 0.6 && x < 200 && state.reach[k] < 1e5 && standing() < 3;
      g.visible = arc.visible = on;
      if (!on) return;
      const y = heights(state.place)(x, 0);
      g.position.set(x, y, 0);
      arc.position.set(-pose.half, Math.max(y, 0) + 0.8, 0);
      arc.scale.setScalar(x + pose.half);
    });

    propagate(calm ? dt * 2 : dt);
    [labels.one, labels.two].forEach((node, k) => {
      const now = told[k] && told[k].until > time ? told[k] : null, text = `Рация ${k + 1}` + (now ? " · " + now.text : "");
      if (node.textContent !== text) node.textContent = text, node.classList.toggle("bad", !!now?.bad), node.classList.toggle("good", !!now && !now.bad);
    });

    snow.material.opacity = pose.cold * 0.85 * pose.land;
    noise.material.opacity = pose.noise * 0.9 * pose.land;
    snow.visible = snow.material.opacity > 0.01;
    noise.visible = noise.material.opacity > 0.01;
    if (snow.visible && !calm) {
      const at = snow.geometry.attributes.position;
      for (let k = 0; k < at.count; k++) {
        const y = at.getY(k) - dt * (7 + k % 5);
        at.setY(k, y < 0 ? 110 : y);
        at.setX(k, at.getX(k) + Math.sin(time * 0.7 + k) * dt * 1.6);
      }
      at.needsUpdate = true;
    }
    if (noise.visible && !calm) {
      const at = noise.geometry.attributes.position;
      for (let k = Math.floor(Math.random() * 6); k < at.count; k += 6) at.setXYZ(k, (Math.random() - 0.5) * pose.half * 2.6, 6 + Math.random() * 60, (Math.random() - 0.5) * 70);
      at.needsUpdate = true;
    }

    // Light follows the subject, so its shadow stays sharp.
    const r = radios[shown - 1].root, close = 1 - pose.land, focus = view === "place" && pose.land > 0.5 ? new THREE.Vector3(0, 0, 0) : r.position;
    const wideLight = lerp(38, 210, pose.land);
    sun.intensity = lerp(glare.near, glare.far, pose.land);
    scene.environmentIntensity = lerp(0.42, 0.55, pose.land);
    relief.tint.show.value = 1 - pose.lift;
    relief.ground.visible = pose.lift < 0.98;
    sun.target.position.copy(focus);
    sun.position.copy(focus).add(new THREE.Vector3(lerp(-90, 34, close), lerp(130, 60, close), lerp(70, 92, close)));
    if (view === "board" && under) sun.position.set(focus.x - 20, focus.y + 30, focus.z - 80);
    rim.target.position.copy(focus);
    rim.position.copy(focus).add(new THREE.Vector3(80, 50, view === "board" && under ? 90 : -90));
    const c = sun.shadow.camera;
    if (Math.abs(c.right - wideLight) > 0.5) {
      Object.assign(c, { left: -wideLight, right: wideLight, top: wideLight, bottom: -wideLight, near: 1, far: 420 });
      c.updateProjectionMatrix();
    }

    if (card.root.visible) {
      paintBoard();
      moveBoard(time, dt);
    }
    if (flight) {
      flight.t = Math.min(1, flight.t + dt / flight.seconds);
      if (flight.t < 1) flight.to = shot(); // the subject itself may still be moving
      const t = flight.t < 0.5 ? 4 * flight.t ** 3 : 1 - (-2 * flight.t + 2) ** 3 / 2;
      camera.position.lerpVectors(flight.from, flight.to.eye, t);
      orbit.target.lerpVectors(flight.look, flight.to.look, t);
      if (flight.t >= 1 && Math.abs(pose.half - target.half) + Math.abs(pose.raise - target.raise) < 0.05) flight = null;
    }
    orbit.update();
    const land = view === "place" && pose.land > 0.8;
    pin(labels.link, route.getPoint(0.5).add(new THREE.Vector3(0, 3, 0)), land);
    radios.forEach((q, k) => pin([labels.one, labels.two][k], q.root.localToWorld(new THREE.Vector3(0, -84, 0)), land, [labels.one, labels.two][k].offsetWidth / 2 + 6));
    pods.slice(0, standing()).forEach(p => pin(p.label, p.root.position.clone().add(new THREE.Vector3(0, -13, 0)), land));
    flags.forEach(({ g }, k) => pin([labels.near, labels.far][k], g.position.clone().add(new THREE.Vector3(0, 21 + k * 8, 0)), land && g.visible, 98));
    renderer.render(scene, camera);
  }
  frame();

  return {
    update(next, radio) {
      const other = radio !== shown;
      state = next;
      shown = radio;
      const newest = state.air.at(-1)?.[13] ?? 0;
      if (lastPacket === null || newest < lastPacket) lastPacket = newest; // the page or the bench has just started
      for (const line of state.air) if (line[13] > lastPacket) lastPacket = line[13], emit(line);
      const road = state.way.join() + state.stations.map(s => +s[0]);
      if (road !== walked) walked = road, route = null;
      radios.forEach(r => { r.picture.needsUpdate = true; });
      const subject = `${state.place} ${wide().toFixed(0)} ${state.height.toFixed(0)}`, pixels = strength.image.data;
      for (let k = 0; k < 256; k++) { // margin of the link against the distance on the map; with pods in the middle the map is even
        const decade = (standing() ? clamp(Math.log10(Math.max(0.1, k / wide() * state.distance)) + 1, 0, 6) : clamp((k - 36) / 25, 0, 6)) * 10, low = Math.floor(decade), next60 = state.curve[Math.min(60, low + 1)];
        pixels[k * 4] = clamp((lerp(state.curve[low], next60, decade - low) + 30) / 110, 0, 1) * 255;
      }
      strength.needsUpdate = true;
      if (other || (view === "place" && framed !== subject)) fly(1.2);
      framed = subject;
    },
    text(name, value) { if (labels[name].textContent !== value) labels[name].textContent = value; },
    look(next) { view = next; parted = view === "board" && pose.open > 0.95 ? 1 : 0; fly(); },
    open(part) { take = part; if (view === "radio") fly(1.2); },
    side(value) { under = value; fly(1.1); },
    paint(value) { mode = value; },
    pick(value) { picked = value; },
    resize() { width = 0; }
  };
}
