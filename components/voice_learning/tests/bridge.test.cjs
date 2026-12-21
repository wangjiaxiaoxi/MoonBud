'use strict';
const test = require('node:test');
const assert = require('node:assert/strict');
const tls = require('node:tls');
const {once} = require('node:events');
const {randomBytes} = require('node:crypto');
const {A,cards,classify,decide} = require('../bridge/intent.cjs');
const {privateAddress,createBridge,tlsOptions,recognize} = require('../bridge/server.cjs');

test('120 cards all reachable and stable',()=>{
  assert.equal(cards.length,120);
  assert.equal(new Set(cards.map(c=>c.glyph)).size,cards.length);
  cards.forEach((c,i)=>{
    assert.equal(classify(c.glyph,0,false).card,i);
    assert.match(c.pinyin,/^[a-z]+[1-4]$/);
  });
  for (const [phrase,glyph] of [['我看到月亮了','月'],['我想看星星','星'],['火车','车'],['下雨','雨'],['两个','二'],['三角形','角'],['正方形','方'],['我看到小鱼了','鱼'],['10','十']]) {
    assert.equal(cards[classify(phrase,0,false).card].glyph, glyph);
  }
  assert.equal(classify('明天',2,false),null);
});
test('quizzes and rest',()=>{
  assert.equal(classify('考考我',3,false).action,A.ASK);
  assert.equal(classify('水',3,true).action,A.IDENTIFIED);
  assert.equal(classify('山',3,true).action,A.SHOW_ANSWER);
  assert.equal(classify('不玩了',3,true).action,A.REST);
  assert.equal(classify('下一个',cards.length-1,false).card,0);
});
test('guard confidence; do not accept arbitrary model output',async()=>{
  const rec={text:'跳跃的动物',confidence:0.9};
  for (const result of [-1,cards.length,0.4,'兔','<command>',{}]) {
    assert.equal((await decide(rec,2,false,async()=>result)).action,A.AGAIN);
  }
  assert.equal((await decide(rec,2,false,async()=>30)).card,30);
  assert.equal((await decide({...rec,confidence:0.1},2,false,async()=>30)).action,A.AGAIN);
  assert.equal((await decide(rec,2,true,async()=>30)).action,A.AGAIN);
});
test('private IPv4 address and key boundaries',()=>{
  for (const ip of ['8.8.8.8','127.0.0.1','0.0.0.0','172.32.0.1','192.168.256.2','example.org']) assert(!privateAddress(ip));
  for (const ip of ['10.1.2.3','172.16.1.1','192.168.1.50']) assert(privateAddress(ip));
  assert.throws(()=>createBridge(Buffer.alloc(32),()=>{}));
});
test('TLS PSK loopback: fragmented synthetic request, card-only response',async(t)=>{
  const key=randomBytes(32);
  const server=createBridge(key,async pcm=>{
    assert.equal(pcm.length,6400);
    assert(pcm.every(x=>x===0));
    return {text:'我看到月亮了',confidence:0.99};
  });
  server.listen(0,'127.0.0.1');
  await once(server,'listening');
  t.after(()=>server.close());
  // Client test uses only a PSK suite. No X.509 is presented or accepted.
  const client=tls.connect({...tlsOptions,host:'127.0.0.1', port:server.address().port,
    pskCallback:()=>({identity:'moonbud-v1',psk:key}),checkServerIdentity:()=>undefined});
  t.after(()=>client.destroy());
  await once(client,'secureConnect');
  assert.equal(client.getCipher().name,'PSK-AES128-GCM-SHA256');
  const req=Buffer.alloc(6410); req.write('MBQ1');req.writeUInt32BE(6400,4);req[8]=20;
  const receive=once(client,'data');
  client.write(req.subarray(0,8));
  client.write(req.subarray(8));
  const [reply]=await receive;
  assert.deepEqual(reply,Buffer.from([77,66,82,49,A.TEACH,0]));
});
test('Windows local recognition accepts synthetic silence only', {skip:process.platform!=='win32'},async()=>{
  const result=await recognize(Buffer.alloc(16000));
  assert(!result.text);
});
