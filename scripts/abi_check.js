// Check the browser's events and accessibility layout against the pinned kit (LICENSE.blood).
import assert from 'node:assert/strict'
import { readFile } from 'node:fs/promises'
import * as abi from '../platform/browser/abi.js'

const SCALAR_LAYOUT = {
  u8: [1, 1], i8: [1, 1], bool: [1, 1],
  u16: [2, 2], i16: [2, 2],
  u32: [4, 4], i32: [4, 4], f32: [4, 4],
  u64: [8, 8], i64: [8, 8], f64: [8, 8],
}

function parseBloodConsts(src) {
  const out = new Map()
  for (const m of src.matchAll(/^pub const ([A-Z0-9_]+)\s*:\s*[a-z0-9_]+\s*=\s*(\d+|0x[0-9a-fA-F]+)(?:[ui]\d+)?\b/gm)) {
    out.set(m[1], Number(m[2]))
  }
  return out
}

function parsePackedStruct(src, name) {
  const re = new RegExp(`@repr\\(C,\\s*nopad\\)[^\\n]*\\npub struct ${name}\\s*\\{([\\s\\S]*?)\\n\\}`)
  const m = src.match(re)
  assert.ok(m, `Could not find @repr(C, nopad) struct ${name}`)
  const offsets = new Map()
  let off = 0
  let maxAlign = 1
  for (const raw of m[1].split('\n')) {
    const line = raw.replace(/\/\/.*$/, '').trim()
    if (!line) continue
    const fm = line.match(/^([a-z0-9_]+)\s*:\s*([a-z0-9_]+)/)
    assert.ok(fm, `Unrecognized field in ${name}: ${line}`)
    const spec = SCALAR_LAYOUT[fm[2]]
    assert.ok(spec, `Unsupported scalar type ${fm[2]} in ${name}.${fm[1]}`)
    const [size, align] = spec
    assert.equal(off % align, 0, `Implicit padding before ${name}.${fm[1]} at ${off}`)
    offsets.set(fm[1], off)
    off += size
    if (align > maxAlign) maxAlign = align
  }
  assert.equal(off % maxAlign, 0, `Implicit tail padding in ${name} (${off})`)
  return { size: off, offsets }
}

const read = rel => readFile(new URL(`../ui/kit/ui/${rel}`, import.meta.url), 'utf8')
const [shellCore, a11y] = await Promise.all([read('window/core.blood'), read('a11y.blood')])

const a11yLayout = parsePackedStruct(a11y, 'A11yNode')
assert.equal(abi.STRIDE.control, a11yLayout.size, 'sizeof(A11yNode) drift')
for (const [k, f] of [
  ['id', 'id'], ['parent', 'parent'], ['x', 'x'], ['y', 'y'], ['w', 'w'], ['h', 'h'],
  ['labelAt', 'label_at'], ['labelLen', 'label_len'], ['valueAt', 'value_at'], ['valueLen', 'value_len'],
  ['posInSet', 'pos_in_set'], ['setSize', 'set_size'], ['role', 'role'], ['flags', 'flags'],
  ['reserved', 'reserved'], ['pad', 'pad'],
]) assert.equal(abi.A11Y[k], a11yLayout.offsets.get(f), `offsetof(A11yNode, ${f}) drift`)

const a11yConsts = parseBloodConsts(a11y)
for (const [k, c] of [
  ['checked', 'CHECKED'], ['expanded', 'EXPANDED'], ['selected', 'SELECTED'],
  ['disabled', 'DISABLED'], ['selectable', 'SELECTABLE'], ['readOnly', 'READ_ONLY'], ['secret', 'SECRET'],
]) assert.equal(abi.A11Y_FLAG[k], a11yConsts.get(c), `${c} drift`)

const roleMap = new Map()
for (const m of a11y.matchAll(/ui\.engine\.Role\.(\w+)\s*=>\s*(\d+)u8/g)) {
  roleMap.set(m[1], Number(m[2]))
}
for (const [k, v] of [
  ['group', 'Group'], ['grid', 'Grid'], ['scrollView', 'ScrollView'], ['list', 'List'],
  ['listItem', 'ListItem'], ['heading', 'Heading'], ['label', 'Label'], ['button', 'Button'],
  ['textField', 'TextField'], ['switch', 'Switch'], ['dialog', 'Dialog'], ['embed', 'Embed'],
]) assert.equal(abi.ROLE[k], roleMap.get(v), `Role.${v} drift`)

const evConsts = parseBloodConsts(shellCore)
for (const [k, c] of [
  ['tick', 'EV_TICK'], ['resize', 'EV_RESIZE'], ['move', 'EV_MOVE'], ['down', 'EV_DOWN'],
  ['up', 'EV_UP'], ['scroll', 'EV_SCROLL'], ['key', 'EV_KEY'], ['text', 'EV_TEXT'],
  ['menu', 'EV_MENU'], ['quit', 'EV_QUIT'], ['hotkey', 'EV_HOTKEY'], ['blur', 'EV_BLUR'],
  ['focus', 'EV_FOCUS'], ['mods', 'EV_MODS'], ['preedit', 'EV_PREEDIT'],
  ['commit', 'EV_COMMIT'], ['a11yAction', 'EV_A11Y_ACTION'], ['keyUp', 'EV_KEY_UP'],
]) assert.equal(abi.EV[k], evConsts.get(c), `${c} drift`)
for (const [k, c] of [
  ['press', 'A11Y_ACT_PRESS'], ['focus', 'A11Y_ACT_FOCUS'], ['voice', 'A11Y_ACT_VOICE'],
]) assert.equal(abi.A11Y_ACT[k], evConsts.get(c), `${c} drift`)

console.log('abi_check: ok')
