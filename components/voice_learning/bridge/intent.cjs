'use strict';

const {cards} = require('../assets/lessons.json');
const A = Object.freeze({ TEACH:0, IDENTIFIED:1, AGAIN:2, REST:3, ASK:4, HELLO:5, ENCOURAGE:6, REPLAY:7, SHOW_ANSWER:8 });
const strip = text => text.normalize('NFKC').replace(/[\s\p{P}]/gu,'');
const glyphIndex = glyph => cards.findIndex(c=>c.glyph===glyph);

function classify(raw, current, quiz) {
  const input = strip(raw).slice(0,80);
  const stay = action => ({action,card:current});
  const teach = card => ({action:A.TEACH,card});
  if (!input) return stay(A.AGAIN);
  if (/不玩|暂停|休息|停下|结束|拜拜|再见/.test(input)) return stay(A.REST);
  if (/^(你|您)好[呀啊吗]?$|^嗨$/.test(input)) return stay(A.HELLO);
  if (/考考我|猜一猜|再考/.test(input)) return {action:A.ASK,card:input.includes('再考') ? (current+1)%cards.length : current};
  if (/不会|不知道|不认识/.test(input)) return stay(A.SHOW_ANSWER);
  if (/^怎么读[呀啊]?$|再读|再说|重复|再来一次/.test(input)) return stay(A.REPLAY);
  if (/下一个|下一张|换一个|再来一个/.test(input)) return teach((current+1)%cards.length);
  if (/我会了|学会了/.test(input)) return stay(A.ENCOURAGE);
  if (/数数|数一数/.test(input)) return teach(glyphIndex('一'));
  if (/学形状|认形状/.test(input)) return teach(glyphIndex('圆'));
  const trimmed = input.replace(/^(我看到了?|我看见了?|我想学|我喜欢|我想看|我认识|这是|教我|我想听|我知道|我想要|有一只|天上有|我有)/,'')
                       .replace(/(怎么写|怎么读|[了啦呢呀啊吧哦吗])$/,'');
  let best = -1, score = 0;
  for (const [index,c] of cards.entries()) {
    for (const literal of [c.glyph,...c.aliases]) {
      // Single-character noise must not turn unknown words like "明天" into cards.
      if (trimmed !== literal && (literal.length<2 || !trimmed.includes(literal))) continue;
      const rating = (trimmed===literal ? 1000 : 0) + literal.length*4 + (index===current ? 1 : 0);
      if (rating > score) { best=index; score=rating; }
    }
  }
  if (best < 0) return null;
  if (quiz) return stay(current===best ? A.IDENTIFIED : A.SHOW_ANSWER);
  return teach(best);
}

// Optional local model as a semantic router only. The PC never sends microphone
// audio to the model, and no generated sentence is played to a child.
async function decide(recognition, current, quiz, route) {
  const retry = {action:A.AGAIN,card:current};
  if (!recognition || typeof recognition.text!=='string' ||
      !Number.isFinite(recognition.confidence) || recognition.confidence<0.42) return retry;
  const direct = classify(recognition.text,current,quiz);
  if (direct) return direct;
  if (!route || quiz || recognition.confidence < 0.6) return retry;
  try {
    const idx = await route(strip(recognition.text).slice(0,64),current);
    if (Number.isInteger(idx) && idx>=0 && idx<cards.length) return {action:A.TEACH,card:idx};
  } catch { /* Do not expose a provider diagnostic or transcript to the speaker. */ }
  return retry;
}

module.exports={A,cards,classify,decide};
