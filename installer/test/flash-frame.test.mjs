import { test } from "node:test";
import assert from "node:assert/strict";
import { flashFrame } from "../flash-frame.mjs";

function input(...packets) {
  const chunks = packets.map(part=>Uint8Array.from(part));
  return {
    buffer:chunks.shift(),
    flushInput(){this.buffer=chunks.shift()||new Uint8Array(0)}
  };
}

test("Backup SLIP handles every split of two escaped frames without swallowing the next one",async()=>{
  const wire=[192,1,219,220,219,221,2,192,192,3,219,221,219,220,4,192];
  for(let i=1;i<wire.length;i++){
    const source=input(wire.slice(0,i),wire.slice(i));
    // A real transport appends new chunks even if the previous frame ended
    // exactly at a read boundary.
    assert.deepEqual([...await flashFrame(source,100)],[1,192,219,2]);
    if(i===8)source.flushInput();
    assert.deepEqual([...await flashFrame(source,100)],[3,219,192,4]);
    assert.equal(source.buffer.length,0);
  }
});

test("Backup SLIP receives a full 4096-byte frame and a coalesced 16-byte digest",async()=>{
  const payload=Uint8Array.from({length:4096},(_,i)=>i&255);
  const bytes=[192];
  for(const n of payload) {
    if(n===192)bytes.push(219,220);
    else if(n===219)bytes.push(219,221);
    else bytes.push(n);
  }
  const digest=Uint8Array.from({length:16},(_,i)=>17-i);
  const source=input([...bytes,192,192,...digest,192]);
  assert.deepEqual(await flashFrame(source,150),payload);
  assert.deepEqual(await flashFrame(source,150),digest);
  assert.equal(source.buffer.length,0);
});

test("Backup SLIP stops on noise, malformed escape, oversized or interrupted data",async()=>{
  for(const [bytes,pattern] of [
    [[1,192],/header/], [[192,192],/Empty/], [[192,219,5,192],/escape/],
    [[192,...new Uint8Array(4097),192],/Oversized/], [[192,1,219],/Incomplete/]
  ])await assert.rejects(flashFrame(input(bytes),25),pattern);
});
