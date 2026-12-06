export function isI386(bytes) {
  if (bytes.length<64) return false;
  const pe=new DataView(bytes.buffer,bytes.byteOffset,bytes.byteLength);
  const nt=pe.getUint32(60,true);
  return nt+26<=bytes.length && pe.getUint16(nt+4,true)===0x14c;
}
