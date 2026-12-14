const assert=require('node:assert/strict'),vm=require('node:vm');
const html=require('fs').readFileSync('WaveshareDeskBot/DeskBotWeb.cpp','utf8').split('R"WEB(')[1].split(')WEB"')[0];
const fields={}, requests=[];
for(const [,id] of html.matchAll(/id=(\w+)/g)) fields[id]={value:'',textContent:'',scrollIntoView(){this.visible=true}};
const ctx={document:{getElementById:id=>fields[id]},setInterval(){},setTimeout,clearTimeout,AbortController,TextEncoder,fetch:async(url,opt)=>{if(url==='/status')throw Error();requests.push(JSON.parse(opt.body));throw Error('offline')}};
vm.runInNewContext(html.split('<script>')[1].split('</script>')[0],ctx);
(async()=>{
 fields.city.value='Praha';await ctx.send('config');assert.equal(requests.length,0);assert.match(fields.feedback.textContent,/souřadnice/);assert(fields.feedback.visible);
 fields.lat.value='50,08'; fields.lon.value='14.4';fields.bodyText.value='unrelated';await ctx.send('config');assert.deepEqual(requests,[{op:'config',city:'Praha',lat:50.08,lon:14.4}]);assert.match(fields.feedback.textContent,/potvrdit/);assert(!fields.save.disabled);
 console.log('OK: incomplete location, visible feedback, decimal comma, isolated payload, offline retry');
})();
