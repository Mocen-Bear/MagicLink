import { sha256 } from '@noble/hashes/sha256';
export type Segment = { id: number; address: string; data: Uint8Array };
export function parseElf(buffer: ArrayBuffer): Segment[] {
  const d = new DataView(buffer),
    u8 = new Uint8Array(buffer);
  const fail = (m: string): never => {
    throw Error(m);
  };
  if (
    d.byteLength < 52 ||
    d.getUint32(0, true) !== 0x464c457f ||
    d.getUint8(4) !== 1 ||
    d.getUint8(5) !== 1 ||
    d.getUint16(16, true) !== 2 ||
    d.getUint16(18, true) !== 40
  )
    fail('仅支持 ARM ELF32 小端可执行文件');
  const off = d.getUint32(28, true),
    size = d.getUint16(42, true),
    count = d.getUint16(44, true);
  if (size < 32 || off + size * count > d.byteLength) fail('程序头损坏');
  const result: Segment[] = [];
  for (let i = 0; i < count; i++) {
    const p = off + i * size;
    if (d.getUint32(p, true) !== 1) continue;
    const file = d.getUint32(p + 4, true),
      addr = d.getUint32(p + 12, true),
      len = d.getUint32(p + 16, true),
      mem = d.getUint32(p + 20, true);
    if (len > mem || file + len > d.byteLength) fail('段长度无效');
    if (!len) continue;
    if (addr < 0x08000000 || addr + len > 0x08200000 || addr + len <= addr)
      fail('无法确定合法 STM32 Flash 加载地址');
    result.push({
      id: 0,
      address: '0x' + addr.toString(16),
      data: u8.slice(file, file + len)
    });
  }
  result.sort((a, b) => Number(a.address) - Number(b.address));
  if (!result.length) fail('没有可烧录的 Flash 段');
  result.forEach((s, i) => {
    s.id = i + 1;
    if (
      i &&
      Number(result[i - 1].address) + result[i - 1].data.length >
        Number(s.address)
    )
      fail('Flash 段重叠');
  });
  return result;
}
export async function manifest(segments: Segment[]) {
  return Promise.all(
    segments.map(async (s) => ({
      id: s.id,
      address: s.address,
      length: s.data.length,
      sha256: Array.from(sha256(s.data))
        .map((x) => x.toString(16).padStart(2, '0'))
        .join('')
    }))
  );
}

export function findSymbol(
  buffer: ArrayBuffer,
  name: string
): number | undefined {
  const d = new DataView(buffer);
  if (d.byteLength < 52) throw Error('ELF 文件过短');
  const shoff = d.getUint32(32, true),
    entsize = d.getUint16(46, true),
    count = d.getUint16(48, true);
  if (!count) return undefined;
  if (entsize < 40 || shoff + entsize * count > d.byteLength)
    throw Error('ELF 节表无效');
  const section = (i: number) => {
    if (i >= count) throw Error('ELF 节索引无效');
    const p = shoff + i * entsize,
      offset = d.getUint32(p + 16, true),
      size = d.getUint32(p + 20, true);
    if (d.getUint32(p + 4, true) !== 8 && offset + size > d.byteLength)
      throw Error('ELF 节越界');
    return { p, offset, size };
  };
  for (let i = 0; i < count; i++) {
    const sym = section(i);
    if (d.getUint32(sym.p + 4, true) !== 2) continue;
    const strings = section(d.getUint32(sym.p + 24, true)),
      size = d.getUint32(sym.p + 36, true);
    if (size < 16 || sym.size % size) throw Error('ELF 符号表无效');
    for (let p = sym.offset; p < sym.offset + sym.size; p += size) {
      const idx = d.getUint32(p, true);
      if (idx >= strings.size) throw Error('ELF 字符串偏移无效');
      let end = strings.offset + idx;
      while (end < strings.offset + strings.size && d.getUint8(end) !== 0)
        end++;
      if (end === strings.offset + strings.size)
        throw Error('ELF 字符串未终止');
      const text = new TextDecoder().decode(
        new Uint8Array(buffer, strings.offset + idx, end - strings.offset - idx)
      );
      if (text === name && d.getUint16(p + 14, true) !== 0)
        return d.getUint32(p + 4, true);
    }
  }
  return undefined;
}
export function normalizeFlashSegments(
  segments: Segment[],
  unit = 1024
): Segment[] {
  if (!Number.isInteger(unit) || unit <= 0) throw Error('Flash 写入单位无效');
  const sorted = [...segments].sort(
    (a, b) => Number(a.address) - Number(b.address)
  );
  const blocks = new Map<number, Uint8Array>();
  let previousEnd = 0;
  for (const seg of sorted) {
    const start = Number(seg.address),
      end = start + seg.data.length;
    if (
      !Number.isSafeInteger(start) ||
      start < 0 ||
      !seg.data.length ||
      end > 0x100000000 ||
      start < previousEnd
    )
      throw Error('Flash 段无效或重叠');
    previousEnd = end;
    let offset = 0;
    while (offset < seg.data.length) {
      const pos = start + offset,
        base = Math.floor(pos / unit) * unit,
        inside = pos - base,
        take = Math.min(unit - inside, seg.data.length - offset);
      let block = blocks.get(base);
      if (!block) {
        block = new Uint8Array(unit);
        block.fill(0xff);
        blocks.set(base, block);
      }
      block.set(seg.data.subarray(offset, offset + take), inside);
      offset += take;
    }
  }
  const addresses = [...blocks.keys()].sort((a, b) => a - b),
    result: Segment[] = [];
  for (let i = 0; i < addresses.length;) {
    let end = i + 1;
    while (
      end < addresses.length &&
      addresses[end] === addresses[end - 1] + unit
    )
      end++;
    const data = new Uint8Array((end - i) * unit);
    for (let j = i; j < end; j++)
      data.set(blocks.get(addresses[j])!, (j - i) * unit);
    result.push({
      id: result.length + 1,
      address: '0x' + addresses[i].toString(16),
      data
    });
    i = end;
  }
  return result;
}
