const fs=require('node:fs'),assert=require('node:assert/strict'),vm=require('node:vm');
const js=fs.readFileSync('main/xm_phone.html','utf8').split('<script>')[1].split('</script>')[0];
const form={},link={},album={},add={},msg={};
let sent;
const ctx={location:{pathname:'/fixture'},document:{getElementById:id=>({form,link,album,add,msg})[id]},
    fetch:async(path,options)=>{sent={path,options};return {ok:true}}};
vm.runInNewContext(js,ctx);
for(const s of ['47604204',' https://www.ximalaya.com/album/47604204 ','收听 https://m.ximalaya.com/album/47604204?abc=1','https://www.ximalaya.com/album/47604204.xml']){
    assert.equal(ctx.albumId(s),'47604204');
}
for(const s of ['0','0001','123456789012','https://www.ximalaya.com/sound/1','https://ximalaya.com.example/album/1','https://ximalaya.com/album/1abc']){
    assert.equal(ctx.albumId(s),'');
}
(async()=>{
 link.value='分享 https://www.ximalaya.com/album/47604204?share=private';
 album.value=' 科学故事 ';
 await form.onsubmit({preventDefault(){}});
 assert.equal(sent.path,'/fixture');
 assert.equal(sent.options.body,'47604204\n科学故事');
 assert.equal(sent.options.credentials,'omit');
 assert.equal(form.hidden,true);
 console.log('PASS mobile form, album IDs, share links and minimal payload');
})();
