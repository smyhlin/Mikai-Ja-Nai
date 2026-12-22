#!/usr/bin/env node
'use strict';
// UI/HTTP contract fixture. Every account/desktop response is synthetic; this
// never opens the user's session or writes to a real account. Real media and
// the C++ adapters have independent fixtures.
const fs = require('node:fs');
const path = require('node:path');
const http = require('node:http');
const {createHash} = require('node:crypto');
const assert = require('node:assert/strict');
const repo = path.resolve(__dirname, '../../..');
const {chromium, webkit} = require(path.join(repo, 'build/browser-driver/node_modules/playwright-core'));
const {verifyResponsive} = require('./responsive.cjs');
const option = (name, fallback) => { const index = process.argv.indexOf(name); return index < 0 ? fallback : process.argv[index + 1]; };
const output = path.resolve(option('--output', path.join(repo, 'build/web-overhaul-features')));
const chrome = option('--chrome', '/opt/google/chrome/chrome');
fs.mkdirSync(output, {recursive: true});
const assets = path.join(repo, 'src/app/companion');
const base = '/fixture/';
const names = ['Frieren: Beyond Journey’s End', 'The Apothecary Diaries', 'A Place Further Than the Universe', 'Violet Evergarden', 'Delicious in Dungeon', 'Mushishi', 'A Silent Voice', 'Оповідь про пригоди, які не закінчуються'];
const requests = [], results = [], errors = [];
const servedAssets = new Map();
let origin;
const histories = new Map([['anime-1', {current:'7',watched:['1','2','3'],offsets:{'7':384},durations:{'7':1422}}], ['anime-old',{current:'2',watched:['1'],offsets:{'2':78},durations:{'2':1200}}]]);
let favorite = null;
let favouriteDelay = 0;
let favouriteReleaseFixture = false;
let providerContinuityFixture = false;
let reportedProvider = "";
let accountEntryStatus = 200;
let accountEntry = {status:'watching',episodes:6,score:8.5,note:'A quiet story.'};
let notificationsRead = false;
let webPlayback = null;
const retiredWebRequests = new Set();
const titleResponseGates = new Map();
let native = {sourceToken:'fixture-native-1',caption:'Frieren · Episode 7',episode:'7',playing:true,position:384,duration:1422,volume:72,muted:false,rate:1,hasVideo:true,hasPreviousEpisode:true,hasNextEpisode:true,processing:{presetId:'1001',backend:'tensorrt',anime4kId:''}};
const summary = (id = 1) => ({ref:'anime-'+id,title:names[(Number(id)-1)%names.length] || 'Earlier title',titles:{english:names[(Number(id)-1)%names.length] || 'Earlier title',ua:'Тайтл '+id,original:'Original title '+id},year:2023,format:'TV',status:'finished',episodes:id===3?null:28,poster:origin+'/art/'+id+'.svg'});
// Raw shapes below mirror the service's public OpenAPI and anonymous examples.
// They deliberately omit the companion's normalized ref/title/poster fields.
const rawAnime=(id=1)=>({ids:{mikai:1000+id,mal:5000+id,slug:'series-'+id},titles:summary(id).titles,images:{poster:{medium:{webp:origin+'/art/'+id+'.svg'}}},year:2023,format:'TV',status:'finished',episodes:{total:28,aired:28}});
const rawPerson=()=>({id:501,slug:'501-director',names:{en:'Keiichirō Saitō',ua:'Кейітіро Сайто'},image:{webp:origin+'/art/3.svg'}});
const rawCharacter=()=>({id:301,slug:'301-frieren',names:{en:'Frieren',ua:'Фрірен'},image:{webp:origin+'/art/1.svg'}});
let collectionIds=[1001,1002];
const pageResult = (items, pages=1) => ({items,page:1,pages,total:items.length});
const wrapped = result => ({result});
const historyData = ref => ({recent:[{...summary(1),history:histories.get('anime-1')||{}}],entries:Array.from(histories,([ref,history])=>({...summary(ref==='anime-1'?1:'old'),ref,history})),page:1,pages:1,total:histories.size,...(ref?{history:histories.get(ref)||{current:'',watched:[],offsets:{},durations:{}}}:{})});
const metadata = {version:'fixture',formats:['TV','Movie','OVA'],statuses:['airing','finished'],seasons:['winter','spring','summer','fall'],animeSortFields:['name','year','views'],sortOrders:['asc','desc'],matchModes:['all','any'],listStatuses:[],collectionIcons:['star','heart'],genres:[{name:'fantasy',ua:'Фентезі'},{name:'drama',ua:'Драма'}],tags:[{name:'journey',ua:'Подорож'}],studios:['Madhouse','Kyoto Animation']};
const balancedDefault = {family:'standard',selectionId:'builtin1002',selectionRevision:'fixture-revision',backend:'tensorrt',anime4kId:'',anime4kScale:1};
const caps = {
  schema:'mikai.companion.capabilities/1',revision:'fixture-revision',
  families:[{id:'none',status:'selectable'},{id:'standard',status:'selectable'}],
  backends:[{id:'tensorrt',label:'TensorRT'}],
  selections:[
    {id:'builtin1001',family:'standard',label:'Quality',category:'builtin',backends:[{id:'tensorrt',status:'selectable'}],stages:[]},
    {id:'builtin1002',family:'standard',label:'Balanced',category:'builtin',backends:[{id:'tensorrt',status:'selectable'}],stages:[{kind:'onnx',label:'Balanced spatial',scale:2}]},
    {id:'builtin_slot:1',family:'standard',label:'Saved interpolation profile',category:'custom',backends:[{id:'tensorrt',status:'selectable'}],stages:[{kind:'rife',label:'RIFE',factorNumerator:2,factorDenominator:1}]}
  ],
  anime4k:[{id:'A',label:'A',status:'selectable'}],
  current:{family:'standard',selectionId:'builtin_slot:1',backend:'tensorrt',anime4kId:'A',anime4kScale:2},
  defaultSelection:balancedDefault
};
function title(ref) { return {...summary(ref==='anime-1'?1:2),ref,description:'An evocative journey across distant landscapes. A deliberately long synopsis checks readable line lengths and wrapping on every screen.',original:'Sousou no Frieren',studio:'Madhouse',source:'Manga',country:'JP',ageRating:'PG-13',episodes:{total:28,aired:28,localized:28,durationMin:24},scores:{mikai:9.2,mal:9.1},genres:metadata.genres,tags:metadata.tags,relations:[{kind:'sequel',anime:summary(2)}],similar:[summary(3),summary(4)],history:histories.get(ref)||{},favourite:ref==='anime-1'?favorite:null,releases:[{id:ref==='anime-2'?'release-2':'release-1',name:ref==='anime-2'?'Second title release':'Ukrainian · Studio release',kind:'voice',teams:[{id:42,slug:'team-one',name:'Team One'}],providers:['ashdi'],episodes:Array.from({length:28},(_,i)=>({number:String(i+1),label:'Episode '+(i+1),kind:'episode'}))}]}; }
function api(route, query, body) {
  if (route==='metadata') return metadata;
  if (route==='capabilities') return caps;
  if (route==='play') {
    assert.equal(body.schema,'mikai.companion.play/2');
    assert.match(body.requestId,/^[a-f0-9]{32}$/);
    assert(!retiredWebRequests.has(body.requestId),'A retired request must not be reused');
    if (webPlayback?.requestId===body.requestId) {
      assert.deepEqual(body,webPlayback,'Replay must preserve the accepted snapshot');
      return {id:body.requestId};
    }
    if (webPlayback) {
      assert.equal(body.previous,webPlayback.requestId,'Replacement must name its owned stream');
      retiredWebRequests.add(webPlayback.requestId);
    }
    assert(['catalogue','direct'].includes(body.source?.kind));
    assert(Number.isFinite(body.startSeconds)&&body.startSeconds>=0);
    webPlayback=structuredClone(body);
    return {id:body.requestId};
  }
  if (route==='state') {
    assert.equal(query.get('id'),webPlayback?.requestId);
    // A control fixture must not pretend to encode media or provide a playable URL.
    return {id:webPlayback.requestId,ready:false,finished:false,phase:0,progress:null,
      sourceProvider:reportedProvider,
      producer:{stage:'preparing',progress:null,sourceDurationSeconds:1422,
        streamStartSeconds:webPlayback.startSeconds,producedUntilSeconds:webPlayback.startSeconds,
        sourceFetchComplete:false,processingComplete:false}};
  }
  if (route==='stop') {
    // The production stop route carries its owner in the query, not JSON.
    const id=query.get('id');
    assert.equal(body,null,'Stop must use the production query-based request');
    assert.match(id,/^[a-f0-9]{32}$/);
    retiredWebRequests.add(id);
    if (webPlayback?.requestId===id) webPlayback=null;
    return {stopped:true};
  }
  if (route==='search'||route==='popular'||route==='ongoing') return pageResult(Array.from({length:query.get('genres')?3:12},(_,i)=>summary(i+1)),2);
  if (route==='title') {
    const result = title(query.get('ref'));
    if (providerContinuityFixture && result.ref === 'anime-1') {
      const first = result.releases[0];
      first.providers = ['ashdi','moon'];
      first.episodes = [
        {number:'7',providers:['ashdi','moon']},
        {number:'8',providers:['ashdi']},
        {number:'9',providers:['moon']}
      ];
      result.releases.push({...first,id:'release-other',name:'Other release',
        providers:['ashdi'],episodes:first.episodes.slice(0,2)});
    }
    if (favouriteReleaseFixture && result.ref === 'anime-1') {
      result.releases.push({...result.releases[0], id:'release-preferred', name:'Preferred collaboration',
        teams:[{slug:'team-one'}, {slug:'team-two'}], providers:['moon']});
    }
    return result;
  }
  if (route==='history') return historyData(query.get('ref'));
  if (route==='history-action') {
    const h=histories.get(body.ref)||{current:'',watched:[],offsets:{},durations:{}};
    if(body.action==='watched'){assert.equal(typeof body.watched,'boolean');h.watched=body.watched?Array.from(new Set([...h.watched,body.episode])):h.watched.filter(x=>x!==body.episode);if(body.watched)delete h.offsets[body.episode];histories.set(body.ref,h);}
    else if(body.action==='reset'){delete h.offsets[body.episode];histories.set(body.ref,h);}
    else if(body.action==='remove-title')histories.delete(body.ref);
    return historyData(body.ref);
  }
  if(route==='favourite')return {favourite:query.get('ref')==='anime-1'?favorite:null};
  if(route==='favourite-action'){favorite=body.action==='clear'?null:{provider:body.provider,teamSlug:body.teamSlug,releaseId:body.releaseId};return {favourite:favorite};}
  if(route==='desktop')return {available:true,accountAvailable:true,build:{version:'0.2.4.2',revision:'web-overhaul-fixture',stamp:'2026-12-01T16:00:00Z'},defaults:{language:'en',theme:'dark'},player:native,settingsSections:['processing','components','customization/general']};
  if(route==='desktop-action'){
    if(body.action==='player'){
      assert.equal(body.sourceToken,native.sourceToken);
      const numeric=['seek','volume','rate'].includes(body.command);
      assert.equal(Object.hasOwn(body,'value'),numeric,'Only numeric native commands accept value');
      if(numeric)assert(Number.isFinite(body.value));
      if(body.command==='pause')native.playing=false;
      if(body.command==='play')native.playing=true;
      if(body.command==='mute')native.muted=!native.muted;
      if(body.command==='seek')native.position=body.value;
      if(body.command==='volume')native.volume=body.value;
      if(body.command==='rate')native.rate=body.value;
    }
    return {accepted:true};
  }
  if(route==='url-history')return {items:['https://example.invalid/long-video-title-with-lots-of-detail.m3u8']};
  if(route==='url-history-action')return {items:[]};
  if(route==='random')return title('anime-2');
  if(route==='updates')return pageResult([{anime:summary(1),episode:7,teamName:'Team One',
    publishedAt:'2026-12-01T08:00:00Z',...(providerContinuityFixture ? {releaseId:'release-1',provider:'moon'} : {})}]);
  if(route==='progress'){
    const ref=body?.ref||webPlayback?.source?.ref||'anime-1';
    const ep=String(body?.episode||webPlayback?.source?.episode||'7');
    const prev=histories.get(ref)||{current:ep,watched:[],offsets:{},durations:{}};
    const watched=body?.finished==='1'&&!prev.watched.includes(ep)?[...prev.watched,ep]:prev.watched;
    const next={...prev,current:ep,watched};
    histories.set(ref,next);
    return {episode:ep,history:next};
  }
  if(route==='schedule')return {days:{monday:[{anime:summary(1),episode:7,airing:'2026-12-01T19:00:00Z'}],tuesday:[{anime:summary(2),episode:4,airing:'2026-12-02T20:00:00Z'}]}};
  if(route==='teams')return pageResult([{ref:'team-one',id:42,name:'Team One',description:'Ukrainian translation and dubbing.',poster:origin+'/art/2.svg',hasVoice:true,hasSubs:true,animeCount:24}]);
  if(route==='team')return {ref:'team-one',id:42,name:'Team One',description:'Ukrainian translation and dubbing.'};
  if(route==='characters')return wrapped({items:[rawCharacter()],page:1,pages:1});
  if(route==='character')return wrapped({...rawCharacter(),description:'An elven mage.',anime:[{id:1001,slug:'series-1',name:'Frieren',nameEn:names[0],role:'main'}]});
  if(route==='people')return wrapped({items:[{ref:'director',name:'Keiichirō Saitō',description:'Director.',image:origin+'/art/3.svg'}],page:1,pages:1});
  if(route==='person')return wrapped({...rawPerson(),biography:'Director.'});
  if(route==='collections')return wrapped({items:[{id:41,name:'Quiet journeys',description:'Stories that take their time.',covers:[{poster:rawAnime(4).images.poster}],animeCount:2}],page:1,pages:1});
  if(route==='collection')return wrapped({ref:'quiet',name:'Quiet journeys',description:'Stories that take their time.'});
  if(route==='blog')return wrapped({items:[{id:15,slug:'new-season',title:'A new season',excerpt:'Notes from the community.',publishedAt:'2026-12-01'}],page:1,pages:1});
  if(route==='blog-post')return wrapped({slug:'new-season',title:'A new season',contentHtml:'<h2>Fixture heading</h2><p>Verified article text <span style="font-weight:700">with emphasis</span>.</p><p><a href="https://example.invalid/journal">Fixture link</a></p><script>window.fixtureUnsafe=true</script><iframe src="https://bad.invalid"></iframe><a href="javascript:alert(1)">Unsafe link</a>'});
  if(route==='character-anime')return pageResult([{id:1001,slug:'series-1',name:names[0],nameEn:names[0],year:2023,format:'TV',role:'main'}]);
  if(route.endsWith('-anime'))return pageResult([rawAnime(1),rawAnime(2)]);
  if(route.endsWith('-characters'))return pageResult([{character:rawCharacter(),role:'main'}]);
  if(route==='anime-staff')return wrapped([{category:'production',items:[{person:rawPerson(),roles:[{slug:'director',en:'Director',ua:'Режисер',category:'production'}]}]}]);
  if(route==='character-voices')return wrapped([{language:'ja',actors:[{person:rawPerson(),animeIds:[1001]}]}]);
  if(route==='person-voices')return pageResult([{anime:rawAnime(1),character:rawCharacter(),role:'main',language:'ja'}]);
  if(route==='person-staff')return pageResult([{anime:rawAnime(1),roles:[{slug:'director',en:'Director',ua:'Режисер'}]}]);
  if(route.endsWith('-comments'))return wrapped({items:[{id:1,author:{name:'Viewer'},text:'A thoughtful episode. <span data-text-spoiler>Fixture plot twist</span>',replies:[{id:2,author:{name:'Another viewer'},text:'Agreed.'}],repliesCount:1,createdAt:'2026-12-01T09:00:00Z'}]});
  if(route==='comment-replies')return wrapped({items:[{id:2,author:{name:'Another viewer'},text:'Agreed.',createdAt:'2026-12-01T09:10:00Z'}]});
  if(route==='licenses')return wrapped({items:[{anime:rawAnime(1),licensedBy:'Licensed Studio',link:'https://example.invalid/license',type:'anime',uaDub:true,uaSubs:false,updatedAt:'2026-12-01'}]});
  if(route==='posters')return wrapped({items:[{anime:rawAnime(1),poster:{id:81,author:'Poster artist',images:{medium:{webp:origin+'/art/1.svg'}}}}]});
  if(route==='translit-systems')return wrapped(['national','simple']);
  if(route==='transliterate')return wrapped({text:'Pryvit'});
  if(route==='account'){
    const section=query.get('section');
    if(section==='entry')return wrapped({anime:summary(1),...accountEntry});
    if(section==='subscription')return wrapped({subscribed:true,fromList:false,subscription:{kind:'sub',allTeams:false,teams:['t_108'],anime:rawAnime(1)}});
    if(section==='collection')return wrapped({id:41,uid:'not-an-api-id',name:'Favorites',description:'The keepers.',visibility:'private',icon:'heart',linkEnabled:false,spoiler:false});
    if(section==='collections')return wrapped({items:[{id:41,uid:'not-an-api-id',name:'Favorites',description:'The keepers.',visibility:'private',animeCount:2}],page:1,pages:1});
    if(section==='saved-collections')return wrapped({items:[{available:true,collection:{id:41,name:'Shared collection',animeCount:2}},{available:false,collection:null,id:12,savedAt:'2026-11-20'}],page:1,pages:1});
    if(section==='collection-anime')return wrapped({items:collectionIds.map((id,position)=>({anime:rawAnime(id-1000),position,note:'',addedAt:'2026-12-01'})),page:1,pages:1,total:collectionIds.length});
    if(section==='notifications')return wrapped({items:[{id:9,type:'newEpisode',newEpisode:{episodes:[8],voiceEpisodes:[8],team:{name:'Team One'},anime:rawAnime(1)},read:notificationsRead,createdAt:'2026-12-01T09:00:00Z'},{id:10,type:'system',system:'Your library is ready.',read:notificationsRead},{id:11,type:'collectionComment',entityType:'collection',entityId:41,read:true}]});
    if(section==='subscriptions')return wrapped({items:[{anime:rawAnime(1),subscription:{kind:'sub',allTeams:false,teams:['t_108']}}],page:1,pages:1});
    return wrapped({items:[{anime:rawAnime(1),status:'watching',episodes:6,score:8.5,note:'A quiet story.'}],page:1,pages:1});
  }
  if(route==='account-action'){
    if(body.action==='notifications.read')notificationsRead=true;
    if(body.action==='collection.reorder')collectionIds=body.payload.animeIds;
    if(body.action==='rewatch.start' || body.action==='rewatch.cancel'){
      const active=body.action==='rewatch.start';
      accountEntry={...accountEntry,rewatching:active,episodes:active?0:12};
      return wrapped(accountEntry);
    }
    return wrapped({ok:true});
  }
  if(route==='batch')return {items:query.get('refs').split(',').map(ref=>({...summary(1),ref}))};
  throw new Error('Unexpected UI fixture API: '+route);
}
const server=http.createServer(async(req,res)=>{
  try{
    const url=new URL(req.url,origin||'http://127.0.0.1');
    if(url.pathname.startsWith(base+'api/')){
      let raw='';for await(const chunk of req){raw+=chunk;if(raw.length>100000)throw new Error('Oversized request');}
      const body=raw?JSON.parse(raw):null,route=url.pathname.slice((base+'api/').length);
      requests.push({route,method:req.method,query:Object.fromEntries(url.searchParams),body});
      if(route==='account'&&url.searchParams.get('section')==='entry'&&accountEntryStatus!==200){res.writeHead(accountEntryStatus,{'Content-Type':'application/json'});res.end(JSON.stringify({error:accountEntryStatus===404?'notFound':'scopeDenied'}));return;}
      if(route==='state'&&url.searchParams.get('id')!==webPlayback?.requestId){res.writeHead(410,{'Content-Type':'application/json'});res.end(JSON.stringify({error:'sessionEnded'}));return;}
      const value=api(route,url.searchParams,body);
      if(route==='title'){
        const gate=titleResponseGates.get(url.searchParams.get('ref'));
        if(gate){gate.requested();await gate.reply;}
      }
      if(route==='favourite-action'&&favouriteDelay)await new Promise(resolve=>setTimeout(resolve,favouriteDelay));
      res.writeHead(200,{'Content-Type':'application/json','Cache-Control':'no-store'});res.end(JSON.stringify(value));return;
    }
    if(url.pathname.startsWith('/art/')){
      const number=Number(url.pathname.match(/\d+/)?.[0])||1;
      const colors=['#24434a','#474663','#665158','#2d4e42','#4f5573','#565044','#5b4257','#28495a'];
      const text=names[(number-1)%names.length].replaceAll('&','&amp;');
      res.writeHead(200,{'Content-Type':'image/svg+xml'});res.end(`<svg xmlns="http://www.w3.org/2000/svg" width="300" height="450"><rect width="300" height="450" fill="${colors[(number-1)%colors.length]}"/><circle cx="210" cy="100" r="56" fill="#ddd9bb"/><path d="M0 400 100 130 220 450M60 450 210 235 300 450" fill="#152c34"/><text x="18" y="425" fill="white" font-size="13" font-family="sans-serif">${text.slice(0,38)}</text></svg>`);return;
    }
    const relative=url.pathname===base?'index.html':url.pathname.slice(base.length);
    if(!['index.html','app.js','app.css','tv-remote.js','hls.js'].includes(relative)){res.writeHead(404);res.end();return;}
    const bytes=fs.readFileSync(path.join(assets,relative)),digest=createHash('sha256').update(bytes).digest('hex');
    if(!servedAssets.has(relative))servedAssets.set(relative,new Set());
    servedAssets.get(relative).add(digest);
    res.writeHead(200,{'Content-Type':relative.endsWith('.js')?'text/javascript':relative.endsWith('.css')?'text/css':'text/html','Cache-Control':'no-store'});res.end(bytes);
  }catch(error){errors.push('server: '+error.message);res.writeHead(400,{'Content-Type':'application/json'});res.end(JSON.stringify({error:'invalidRequest'}));}
});
function record(name,data={}){results.push({name,pass:true,...data});console.log('PASS '+name);}
async function delayedBrowseFilterContracts(browser) {
  const bookmarked = {formats:'TV', statuses:'airing', seasons:'spring'};
  const searches = response => new URL(response.url()).pathname === base + 'api/search';
  const expectedChips = ['Format: TV ×', 'Season: spring ×', 'Status: airing ×'];
  for (const scenario of ['cold', 'closed draft', 'open draft']) {
    const page = await browser.newPage({locale:'en-GB'});
    page.on('pageerror', error => errors.push(error.message));
    let releaseMetadata;
    const metadataGate = new Promise(resolve => { releaseMetadata = resolve; });
    try {
      await page.route(/\/api\/metadata(?:\?|$)/, async route => {
        await metadataGate;
        await route.fulfill({json:wrapped(metadata)});
      });
      const url = origin + base + '#browse?page=1&' + new URLSearchParams(bookmarked);
      const [initial] = await Promise.all([page.waitForResponse(searches), page.goto(url)]);
      assert.deepEqual(Object.fromEntries(new URL(initial.url()).searchParams),
        {q:'', page:'1', sort:'name', ...bookmarked});

      const filters = page.locator('#catalogue-filters');
      const disclosure = filters.locator(':scope > summary');
      const advanced = filters.locator('#catalogue-filters-advanced');
      const from = filters.locator('input[name="year_from"]');
      const teams = advanced.locator('input[name="teams"]');
      const select = name => filters.locator(`select[name="${name}"]`);
      const chips = page.locator('#catalogue-tools .active-filters button');
      await filters.getByText('Loading filter choices…', {exact:true}).waitFor({state:'attached'});
      assert.equal(await filters.getAttribute('open'), null);
      assert.deepEqual((await chips.allTextContents()).sort(), expectedChips);

      if (scenario !== 'cold') {
        await disclosure.click();
        await from.fill('2020');
        await advanced.locator('summary').click();
        await teams.fill('42');
        assert.equal(await select('statuses').inputValue(), 'airing');
        await select('statuses').selectOption('');
        if (scenario === 'closed draft') await disclosure.click();
      }
      releaseMetadata();

      if (scenario === 'open draft') await filters.getByRole('button', {name:'Sync now', exact:true}).click();
      await select('formats').locator('option[value="OVA"]').waitFor({state:'attached'});
      if (scenario !== 'open draft') {
        assert.equal(await filters.getAttribute('open'), null);
        await disclosure.click();
      }
      assert.deepEqual((await chips.allTextContents()).sort(), expectedChips);
      assert.equal(page.url(), url);
      assert.equal(await select('formats').inputValue(), 'TV');
      assert.equal(await select('seasons').inputValue(), 'spring');
      assert.equal(await select('statuses').inputValue(), scenario === 'cold' ? 'airing' : '');

      const edited = {...bookmarked};
      if (scenario === 'cold') {
        await from.fill('2020');
      } else {
        assert.equal(await from.inputValue(), '2020');
        assert.equal(await teams.isVisible(), true);
        assert.equal(await teams.inputValue(), '42');
        delete edited.statuses;
        edited.teams = '42';
      }
      const [applied] = await Promise.all([
        page.waitForResponse(searches), filters.locator('button[type="submit"]').click()
      ]);
      assert.deepEqual(Object.fromEntries(new URL(applied.url()).searchParams),
        {q:'', page:'1', sort:'name', yearFrom:'2020', ...edited});
      const hashParams = new URLSearchParams(new URL(page.url()).hash.slice('#browse?'.length));
      assert.deepEqual(Object.fromEntries(hashParams), {page:'1', year_from:'2020', ...edited});
      record(scenario === 'cold'
        ? 'Browse loads bookmarked choices to match the chips and retains them on year submit'
        : `Browse preserves edits and an explicit clear through delayed metadata with a ${scenario}`);
    } finally {
      releaseMetadata();
      await page.unrouteAll({behavior:'wait'});
      await page.close();
    }
  }
}
async function browseFilterContracts(page) {
  await page.locator('#nav-browse').click();
  await page.waitForURL(url => url.hash === '#browse?');
  const cards = page.locator('body[data-view="browse"] #results[aria-busy="false"] a.card');
  await cards.first().waitFor();

  const filters = page.locator('#catalogue-filters');
  const summary = filters.locator(':scope > summary');
  const advanced = filters.locator('#catalogue-filters-advanced');
  const from = filters.locator('input[name="year_from"]');
  const to = filters.locator('input[name="year_to"]');
  const licensed = filters.locator('select[name="licensed"]');
  const teams = advanced.locator('input[name="teams"]');
  const submit = filters.locator('button[type="submit"]');
  const rangeError = filters.locator('#catalogue-year-range-error');
  const cardLinks = () => cards.evaluateAll(nodes => nodes.map(node => node.getAttribute('href')));
  const isSearch = url => new URL(url).pathname === base + 'api/search';
  let searchCount = 0;
  const trackSearch = request => { if (isSearch(request.url())) ++searchCount; };
  const apply = async expected => {
    const [response] = await Promise.all([
      page.waitForResponse(response => isSearch(response.url())), submit.click()
    ]);
    assert.deepEqual(Object.fromEntries(new URL(response.url()).searchParams), {
      q: '', page: '1', sort: 'name', ...expected
    });
    assert.equal(response.ok(), true);
    await cards.first().waitFor();
  };

  page.on('request', trackSearch);
  try {
    await summary.click();
    await from.fill('1990');
    await to.fill('2025');
    await apply({yearFrom:'1990', yearTo:'2025'});
    const appliedUrl = page.url();
    const appliedCards = await cardLinks();
    const appliedSearchCount = searchCount;

    await summary.click();
    const checkRejectedRange = async () => {
      assert.equal(await rangeError.isVisible(), true);
      assert.equal(await rangeError.textContent(), 'From year must be earlier than or equal to To year.');
      for (const year of [from, to]) {
        assert.equal(await year.getAttribute('aria-invalid'), 'true');
        assert.equal(await year.getAttribute('aria-describedby'), await rangeError.getAttribute('id'));
      }
      assert.equal(await from.inputValue(), '2025');
      assert.equal(await to.inputValue(), '2020');
      assert.equal(page.url(), appliedUrl);
      assert.deepEqual(await cardLinks(), appliedCards);
      assert.equal(await page.locator('#retry-catalogue').isVisible(), false);
      assert.equal(searchCount, appliedSearchCount);
    };
    await from.fill('2025');
    await to.fill('2020');
    await submit.click();
    await checkRejectedRange();

    await to.fill('2025');
    assert.equal(await rangeError.textContent(), '');
    assert.equal(await to.getAttribute('aria-invalid'), null);
    await to.fill('2020');
    await from.press('Enter');
    await checkRejectedRange();
    record('Browse rejects reversed years inline by mouse and keyboard without changing results or searching');

    await to.fill('2025');
    await apply({yearFrom:'2025', yearTo:'2025'});
    await summary.click();
    await to.fill('');
    await apply({yearFrom:'2025'});
    await summary.click();
    await from.fill('');
    await to.fill('2025');
    await apply({yearTo:'2025'});
    assert.equal(searchCount, appliedSearchCount + 3);
    record('Browse accepts equal years and either single year bound');

    const beforeLocale = page.url();
    const beforeLocaleSearches = searchCount;
    await summary.click();
    await from.fill('2020');
    await licensed.selectOption('true');
    await advanced.locator('summary').click();
    await teams.fill('42');
    await page.locator('#language').click();
    assert.equal(await page.locator('html').getAttribute('lang'), 'uk');
    assert.equal(await filters.getByLabel('Від року', {exact:true}).inputValue(), '2020');
    assert.equal(await to.inputValue(), '2025');
    assert.equal(await licensed.inputValue(), 'true');
    assert.equal(await licensed.locator('option:checked').textContent(), 'Так');
    assert.equal(await teams.isVisible(), true);
    assert.equal(await teams.inputValue(), '42');
    assert.equal(await submit.textContent(), 'Застосувати');
    assert.equal(page.url(), beforeLocale);
    assert.equal(searchCount, beforeLocaleSearches);

    await summary.click();
    await page.locator('#language').click();
    assert.equal(await from.isVisible(), false);
    assert.equal(page.url(), beforeLocale);
    assert.equal(searchCount, beforeLocaleSearches);
    await summary.click();
    assert.equal(await teams.isVisible(), true);
    assert.equal(await from.inputValue(), '2020');
    assert.equal(await licensed.inputValue(), 'true');
    assert.equal(await teams.inputValue(), '42');
    await apply({yearFrom:'2020', yearTo:'2025', licensed:'true', teams:'42'});
    assert.equal(searchCount, beforeLocaleSearches + 1);
    const appliedFilters = new URLSearchParams(new URL(page.url()).hash.slice('#browse?'.length));
    assert.equal(appliedFilters.get('year_from'), '2020');
    assert.equal(appliedFilters.get('licensed'), 'true');
    assert.equal(appliedFilters.get('teams'), '42');
    record('Browse translates filters in place across locale changes and submits the retained draft');

    await summary.click();
    await filters.locator('details.filter-section').filter({has:page.locator('input[name="genres"]')}).locator('summary').click();
    await filters.locator('input[name="genres"][value="fantasy"]').check();
    await apply({genres:'fantasy', yearFrom:'2020', yearTo:'2025', licensed:'true', teams:'42'});
    assert.equal(await cards.count(), 3);
    record('filter UI passes canonical genre and URL state');
  } finally {
    page.off('request', trackSearch);
  }
}
async function capabilityRaceContracts(browser) {
  const page = await browser.newPage();
  const routePattern = /\/api\/capabilities(?:\?|$)/;
  try {
    await page.goto(origin + base + '#title/anime-1');
    await page.waitForFunction(() => capabilities && !capabilitiesLoading && details?.ref === 'anime-1');
    const latest = {...caps, revision:'new-inventory'};
    const previous = {...caps, revision:'old-inventory', selections:caps.selections.slice(0,2)};
    for (const olderFails of [false, true]) {
      for (const newerSettlesFirst of [true, false]) {
        await page.evaluate(() => changeProcessing('selectionId', 'builtin1001'));
        const gates = Array.from({length:2}, () => {
          let capture;
          const requested = new Promise(resolve => { capture = resolve; });
          return {capture,requested};
        });
        let requestIndex = 0;
        const handle = route => new Promise(resolve => {
          gates[requestIndex++].capture(async (value, failure = false) => {
            await route.fulfill({status:failure ? 503 : 200,
              json:failure ? {error:'capabilitiesFailed'} : value});
            resolve();
          });
        });
        await page.route(routePattern, handle);
        await page.evaluate(() => { window.pcRefresh = loadCapabilities(); });
        const settleRefresh = await gates[0].requested;
        await page.evaluate(() => { window.pcImport = loadCapabilities(true); });
        const settleImport = await gates[1].requested;
        const checkState = async (revision, choice, enabled) => {
          assert.deepEqual(await page.evaluate(() => ({
            revision:capabilities?.revision,
            saved:JSON.parse(localStorage.getItem('mikai-web-processing'))?.selectionId,
            play:!el('play').disabled
          })), {revision,saved:choice,play:enabled});
        };
        if (newerSettlesFirst) {
          await settleImport(latest);
          await page.evaluate(() => window.pcImport);
          await checkState('new-inventory','builtin_slot:1',true);
          await settleRefresh(previous,olderFails);
          await page.evaluate(() => window.pcRefresh);
          await checkState('new-inventory','builtin_slot:1',true);
        } else {
          const previousRevision = await page.evaluate(() => capabilities.revision);
          await settleRefresh(previous,olderFails);
          await page.evaluate(() => window.pcRefresh);
          await checkState(previousRevision,'builtin1001',false);
          await settleImport(latest);
          await page.evaluate(() => window.pcImport);
          await checkState('new-inventory','builtin_slot:1',true);
        }
        await page.unroute(routePattern, handle);
      }
    }
    await page.evaluate(() => loadCapabilities());
    assert.equal(await page.evaluate(() => processingChoice.selectionId), 'builtin_slot:1');
    record('capability refresh and explicit PC import resolve overlapping success and failure without losing Play or the saved model');
  } finally {
    await page.close();
  }
}

async function failedGenerationContracts(page, navigate) {
  providerContinuityFixture = true;
  reportedProvider = 'ashdi';
  const begin = async (provider, height, episode = '7') => {
    const previous = await page.evaluate(() => ownedReceipt?.id || '');
    await page.evaluate(({provider,height,episode}) => {
      const selection = selectedPlayback();
      const source = {...selection.source,release:'release-1',height,episode};
      if (provider) source.provider = provider; else delete source.provider;
      startEpisode({...selection,source,release:source.release,height,episode});
    }, {provider,height,episode});
    await page.waitForFunction(old => ownedReceipt?.id && ownedReceipt.id !== old && !ownedReceipt.pending, previous);
  };
  const importCaption = () => page.evaluate(() => importSubtitles({
    name:'source.vtt',size:100,text:async () => 'WEBVTT\n\n00:06.000 --> 00:08.000\nImported caption'
  }));
  const captions = () => page.evaluate(() => [externalSubtitleName,externalSubtitleCues.length,externalSubtitleTrack.mode]);
  const settle = () => page.evaluate(() => {
    pollController?.abort();
    setPreparing(false);
    screen.hidden = false;
    updateTransport();
  });
  const failAt = (origin,clock,paused) => page.evaluate(({origin,clock,paused}) => {
    producerState = {streamStartSeconds:origin,sourceDurationSeconds:1422};
    mediaUrl = new URL('test.mp4',location.href).href;
    for (const [key,value] of Object.entries({currentSrc:mediaUrl,readyState:3,currentTime:clock,paused}))
      Object.defineProperty(video,key,{configurable:true,value});
    try {
      rememberFailedPlayhead();
      detachVideo();
      playbackFailure('videoFailed');
    } finally {
      for (const key of ['currentSrc','readyState','currentTime','paused']) delete video[key];
    }
  }, {origin,clock,paused});
  const nextPlay = async previous => {
    await page.waitForFunction(old => ownedReceipt?.id && ownedReceipt.id !== old && !ownedReceipt.pending,previous);
    return requests.findLast(row => row.route === 'play').body;
  };
  try {
    await navigate('#title/anime-1');
    await page.waitForFunction(() => details?.ref === 'anime-1' && !el('play').disabled);
    await begin('ashdi',1080);
    await settle();
    await importCaption();
    await begin('ashdi',720);
    await settle();
    assert.deepEqual(await captions(),['source.vtt',1,'showing']);

    // A pending read belongs to the old provider too.
    await page.evaluate(() => {
      window.captionRead = importSubtitles({name:'late.vtt',size:100,
        text:() => new Promise(resolve => { window.finishCaptionRead = resolve; })});
    });
    reportedProvider = 'moon';
    await begin('moon',720);
    await settle();
    await page.evaluate(async () => {
      window.finishCaptionRead('WEBVTT\n\n00:06.000 --> 00:08.000\nOld provider');
      await window.captionRead;
    });
    assert.deepEqual(await captions(),['',0,'disabled']);
    await importCaption();
    await begin('',720);
    await page.waitForFunction(() => producerState && playbackProvider === 'moon');
    await settle();
    assert.deepEqual(await captions(),['source.vtt',1,'showing']);
    reportedProvider = 'ashdi';
    await begin('',480);
    await page.waitForFunction(() => playbackProvider === 'ashdi');
    await settle();
    assert.deepEqual(await captions(),['',0,'disabled']);
    await importCaption();
    await begin('',480,'8');
    await settle();
    assert.deepEqual(await captions(),['',0,'disabled']);
    record('captions follow the effective provider and episode while surviving same-source quality changes');

    await failAt(0,42,true);
    const first = await page.evaluate(() => ownedReceipt.id);
    await page.evaluate(() => { el('video-encoder').value = 'cpu'; applyPlayerSettings(); });
    const picture = await nextPlay(first);
    assert.equal(picture.startSeconds,42);
    assert.equal(picture.videoEncoder,'cpu');
    assert.equal(await page.evaluate(() => ownedReceipt.paused),true);
    await settle();
    await failAt(300,120,true);
    await page.evaluate(() => openPlayerPanel('desktop'));
    const handoff = page.waitForRequest(request => request.url().includes('/api/desktop-action') &&
      request.postDataJSON()?.action === 'title');
    await page.getByRole('button',{name:'Continue on PC from here',exact:true}).click();
    assert.deepEqual((await handoff).postDataJSON(),{action:'title',ref:'anime-1',releaseId:'release-1',
      episode:'8',timeSeconds:420,provider:'ashdi',team:'team-one'});
    await page.evaluate(() => openPlayerPanel('source'));
    await page.locator('#player-source-quality').selectOption('720');
    await page.locator('#player-apply-source').click();
    const source = await nextPlay(picture.requestId);
    assert.equal(source.startSeconds,420);
    assert.equal(await page.evaluate(() => ownedReceipt.paused),true);
    await settle();
    await begin('moon',720);
    await settle();
    assert.equal(await page.evaluate(() => failedPlaybackCheckpoint()),null);
    record('Picture and Source Apply and PC handoff retain the failed generation position, exact release and pause intent');
  } finally {
    await page.evaluate(() => stopPlayback());
    providerContinuityFixture = false;
    reportedProvider = "";
  }
}

async function providerContinuityContracts(page, navigate) {
  providerContinuityFixture = true;
  const lastPlay = () => requests.findLast(row => row.route === 'play')?.body;
  const settle = async previous => {
    await page.waitForFunction(old => ownedReceipt?.id && ownedReceipt.id !== old && !ownedReceipt.pending, previous);
    await page.evaluate(() => {
      pollController?.abort();
      setPreparing(false);
      screen.hidden = false;
      updateTransport();
    });
    return lastPlay();
  };
  await navigate('#explore/updates');
  await page.locator('.explore-results a[href*="provider=moon"]').click();
  await page.waitForFunction(() => details?.opening?.provider === 'moon' && !el('play').disabled);
  await page.evaluate(() => { el('height').value = '1080'; });
  const before = lastPlay()?.requestId || '';
  await page.locator('#play').click();
  let active = await settle(before);
  assert.equal(active.source.provider, 'moon');
  assert.equal(active.source.episode, '7');

  await page.evaluate(() => { seekTarget = 96; openPlayerPanel('source'); });
  await page.locator('#player-source-quality').selectOption('720');
  assert.equal(await page.locator('#player-episode-list [data-episode="8"]').count(), 0);
  await page.locator('#player-apply-source').click();
  active = await settle(active.requestId);
  assert.deepEqual(active.source, {kind:'catalogue', ref:'anime-1', release:'release-1', episode:'7', height:720, provider:'moon'});
  assert.equal(active.startSeconds, 96);

  await page.evaluate(() => {
    mediaUrl = "/fixture/provider-playback";
    Object.defineProperty(video, "currentSrc", {configurable:true,value:mediaUrl});
    Object.defineProperty(video, "ended", {configurable:true,value:true});
    pollController = new AbortController();
    mediaFinished = true;
    completionHandled = false;
    el("autoplay-next").checked = true;
    updateTransport();
    finishEpisode();
  });
  active = await settle(active.requestId);
  await page.evaluate(() => { delete video.currentSrc; delete video.ended; });
  assert.equal(active.source.episode, '9');
  assert.equal(active.source.provider, 'moon');
  assert.deepEqual(await page.evaluate(() => activePlaybackEpisodes().map(item => item.number)), ['7','9']);

  await page.evaluate(() => adjacentEpisode(1));
  assert.equal(lastPlay().requestId, active.requestId);
  await page.evaluate(() => adjacentEpisode(-1));
  active = await settle(active.requestId);
  assert.equal(active.source.episode, '7');
  assert.equal(active.source.provider, 'moon');

  await page.evaluate(() => openPlayerPanel('source'));
  await page.locator('#player-release').selectOption('release-other');
  await page.locator('#player-apply-source').click();
  active = await settle(active.requestId);
  assert.equal(active.source.release, 'release-other');
  assert.equal(Object.hasOwn(active.source, 'provider'), false);
  await page.evaluate(() => adjacentEpisode(1));
  active = await settle(active.requestId);
  assert.equal(active.source.episode, '8');
  assert.equal(Object.hasOwn(active.source, 'provider'), false);
  await page.locator('#stop').click();
  await page.locator('#watch-dock').waitFor({state:'hidden'});
  providerContinuityFixture = false;
  record('quality changes retain the provider and playhead; autoplay and navigation follow provider availability');
}

async function fullscreenContracts(page) {
  const playRequests=()=>requests.filter(row=>row.route==='play');
  const enterFullscreen=async()=>{
    if(!await page.evaluate(()=>!!document.fullscreenElement)) await page.locator('#fullscreen').click();
    await page.waitForFunction(()=>document.fullscreenElement?.id==='player-frame');
    const bounds=await page.locator('#player-frame').evaluate(node=>{
      const r=node.getBoundingClientRect();return {left:r.left,top:r.top,right:r.right,bottom:r.bottom,width:innerWidth,height:innerHeight};
    });
    assert(Math.abs(bounds.left)<=1&&Math.abs(bounds.top)<=1&&Math.abs(bounds.right-bounds.width)<=1&&Math.abs(bounds.bottom-bounds.height)<=1,'Native fullscreen must fill the viewport: '+JSON.stringify(bounds));
  };
  const openPanel=async(name,opener)=>{
    if(await page.locator('#player-more').getAttribute('open')===null)
      await page.locator(opener||'#player-more > summary').click();
    await page.locator('[data-player-panel="'+name+'"]').click();
    await page.locator('#player-panel-'+name).waitFor({state:'visible'});
    assert.equal(await page.locator('#player-panel-'+name).evaluate(node=>document.fullscreenElement?.contains(node)),true);
  };
  const openDisclosure=async id=>{
    if(await page.locator('#'+id).getAttribute('open')===null) await page.locator('#'+id+' > summary').click();
  };
  const pausedPosition=async()=>{
    await page.evaluate(()=>{
      // This fixture checks ownership and controls, not decoding or GPU output.
      // A pending seek supplies an absolute clock without faking a playable URL.
      pollController?.abort();setPreparing(false);
      seekTarget=73.25;desiredPlaying=false;
      ownedReceipt.paused=true;rememberReceipt(ownedReceipt);
      screen.hidden=false;el('now-playing').textContent=playbackLabel();
      updateTransport();
    });
  };
  const waitAccepted=async previous=>{
    await page.waitForFunction(old=>ownedReceipt?.id&&ownedReceipt.id!==old&&!ownedReceipt.pending,previous);
    await page.evaluate(()=>{
      // Advance only the UI contract state; no response claims a playable frame.
      pollController?.abort();setPreparing(false);screen.hidden=false;updateTransport();
    });
    return playRequests().at(-1).body;
  };
  const expectedEncoding={preset:'quality',quality:18,maxBitrateKbps:12000,segmentSeconds:4,cpuThreads:8,delivery:'1080p60'};
  const defaults={preset:'balanced',quality:-1,maxBitrateKbps:0,segmentSeconds:2,cpuThreads:0,delivery:'native'};
  await page.setViewportSize({width:1366,height:1024});
  await pausedPosition();
  await page.evaluate(()=>{window.fixtureVideo=video;window.fixtureProcessingPanel=el('processing-panel');window.fixturePlayForm=el('play-form');});
  await enterFullscreen();
  for(const name of ['source','processing','tracks','information','desktop']) await openPanel(name);
  assert.equal(await page.evaluate(()=>['stop','previous-episode','next-episode','player-more','player-media-info','player-more-content','processing-panel'].every(id=>document.fullscreenElement.contains(document.getElementById(id)))),true);
  assert.equal(await page.locator('#processing-panel').count(),1);
  assert.equal(await page.evaluate(()=>video===window.fixtureVideo&&el('processing-panel')===window.fixtureProcessingPanel&&el('play-form')===window.fixturePlayForm),true);
  record('all five real player panels and session controls remain inside actual Chromium fullscreen');

  await page.keyboard.press('Escape');
  await enterFullscreen();
  await page.locator('#player-settings-toggle').click();
  await page.locator('[data-player-panel="processing"]').focus();
  await page.keyboard.press('ArrowRight');
  assert.equal(await page.locator('[data-player-panel="tracks"]').getAttribute('aria-selected'),'true');
  assert.equal(await page.evaluate(()=>document.activeElement?.dataset.playerPanel),'tracks');
  await page.keyboard.press('Home');
  assert.equal(await page.locator('[data-player-panel="source"]').getAttribute('aria-selected'),'true');
  await page.keyboard.press('End');
  assert.equal(await page.locator('[data-player-panel="desktop"]').getAttribute('aria-selected'),'true');
  assert.equal(await page.locator('[data-player-panel][tabindex="0"]').count(),1);
  await page.keyboard.press('Escape');
  assert.equal(await page.locator('#player-more').getAttribute('open'),null);
  assert.equal(await page.evaluate(()=>document.activeElement?.id),'player-settings-toggle');
  await enterFullscreen();
  await page.locator('#player-tracks-toggle').click();
  await page.locator('#player-drawer-backdrop').click({position:{x:20,y:100}});
  assert.equal(await page.locator('#player-more').getAttribute('open'),null);
  assert.equal(await page.evaluate(()=>document.activeElement?.id),'player-tracks-toggle');
  record('fullscreen drawer supports roving tabs and keyboard/backdrop dismissal with opener focus restoration');

  await openPanel('processing','#player-settings-toggle');
  await openDisclosure('picture-settings');
  await openDisclosure('encoding-settings');
  await page.locator('#encoding-settings .encoding-advanced > summary').click();
  const beforeDraft=playRequests().length;
  await page.locator('#processing-family').selectOption('standard');
  await page.locator('#model').selectOption('builtin1001');
  await page.locator('#processing-backend').selectOption('tensorrt');
  await page.locator('#anime4k').selectOption('A');
  await page.locator('#anime4k-scale').selectOption('4');
  await page.locator('#video-encoder').selectOption('cpu');
  for(const [id,value] of [['encoding-preset','quality'],['delivery-budget','1080p60'],['encoding-quality','18'],['encoding-bitrate','12000'],['encoding-segment','4'],['encoding-threads','8']])
    await page.locator('#'+id).selectOption(value);
  await page.waitForTimeout(80);
  assert.equal(playRequests().length,beforeDraft,'Editing settings must not replace a stream');
  assert.equal(await page.evaluate(()=>document.fullscreenElement?.contains(el('player-apply-settings'))),true);
  assert.equal(await page.locator('#player-settings-state').isVisible(),true);
  await page.reload();
  await page.locator('#connection[data-state="ready"]').waitFor();
  await page.waitForFunction(()=>ownedReceipt&&!ownedReceipt.pending&&capabilities&&!capabilitiesLoading);
  assert.equal(playRequests().length,beforeDraft,'Reload must recover ownership without applying the draft');
  assert.equal(await page.locator('#anime4k').inputValue(),'A');
  assert.equal(await page.locator('#anime4k-scale').inputValue(),'4');
  assert.equal(await page.locator('#video-encoder').inputValue(),'cpu');
  assert.deepEqual(await page.evaluate(()=>streamEncodingChoice()),expectedEncoding);
  record('fullscreen processing and encoding drafts persist through reload without implicit application');

  await pausedPosition();
  await page.evaluate(()=>{window.fixtureVideo=video;window.fixtureProcessingPanel=el('processing-panel');});
  await enterFullscreen();
  await openPanel('processing','#player-settings-toggle');
  const beforeApply=await page.evaluate(()=>ownedReceipt.id);
  await page.locator('#player-apply-settings').click();
  const applied=await waitAccepted(beforeApply);
  assert.equal(applied.previous,beforeApply);
  assert.equal(applied.startSeconds,73.25);
  assert.deepEqual(applied.processing,{family:'standard',selectionId:'builtin1001',selectionRevision:caps.revision,backend:'tensorrt',anime4kId:'A',anime4kScale:4});
  assert.equal(applied.videoEncoder,'cpu');
  assert.deepEqual(applied.streamEncoding,expectedEncoding);
  assert.equal(await page.evaluate(()=>ownedReceipt.paused&&!desiredPlaying),true);
  assert.equal(await page.evaluate(()=>video===window.fixtureVideo&&el('processing-panel')===window.fixtureProcessingPanel&&document.fullscreenElement?.contains(video)),true);
  record('explicit in-player Apply owns a fresh generation at the absolute position with paused intent');
  await openPanel('processing','#player-settings-toggle');
  const beforePictureReset=playRequests().length;
  await page.locator('#reset-processing').click();
  assert.deepEqual(await page.evaluate(()=>processingSnapshot()),balancedDefault);
  assert.equal(playRequests().length,beforePictureReset);
  assert.equal(await page.locator('#player-settings-state').getAttribute('data-pending'),'true');
  assert.deepEqual(await page.evaluate(()=>ownedReceipt.payload.processing),applied.processing);
  await page.locator('#player-drawer-close').click();
  record('Reset to Balanced changes only the draft of an active paused stream');

  await openPanel('processing','#player-settings-toggle');
  await openDisclosure('encoding-settings');
  if(await page.locator('#encoding-settings .encoding-advanced').getAttribute('open')===null)
    await page.locator('#encoding-settings .encoding-advanced > summary').click();
  const beforeReset=playRequests().length;
  await page.locator('#reset-encoding').click();
  assert.equal(await page.locator('#video-encoder').inputValue(),'auto');
  assert.deepEqual(await page.evaluate(()=>streamEncodingChoice()),defaults);
  assert.equal(await page.evaluate(()=>Object.keys(encodingControls).every(key=>localStorage.getItem('mikai-web-encoding-'+key)===null)&&localStorage.getItem('mikai-web-video-encoder')===null),true);
  assert.equal(playRequests().length,beforeReset);
  record('encoding Reset clears persisted overrides and remains a draft until Apply');

  await page.keyboard.press('Escape');
  if(await page.evaluate(()=>!!document.fullscreenElement)) await page.locator('#fullscreen').click();
  await page.evaluate(()=>go('#title/anime-2'));
  await page.waitForFunction(()=>details?.ref==='anime-2'&&!el('title-content').hidden);
  assert.equal(await page.evaluate(()=>playing.ref),'anime-1');
  assert.equal(await page.evaluate(()=>video===window.fixtureVideo&&el('processing-panel')===window.fixtureProcessingPanel),true);
  await pausedPosition();
  await enterFullscreen();
  await openPanel('source','#player-episodes-toggle');
  assert.equal(await page.locator('#player-release').inputValue(),'release-1');
  assert.equal(await page.locator('#player-episode-list [data-episode="7"]').getAttribute('aria-current'),'true');
  await openPanel('tracks');
  await page.locator('#player-more-content input[type="file"]').setInputFiles({name:'fullscreen.vtt',mimeType:'text/vtt',buffer:Buffer.from('WEBVTT\n\n00:01:10.000 --> 00:01:20.000\nFullscreen local caption\n')});
  await page.waitForFunction(()=>externalSubtitleName==='fullscreen.vtt'&&externalSubtitleCues.length===1);
  await openPanel('source');
  await page.locator('#player-source-quality').selectOption('720');
  const previousSource=await page.evaluate(()=>ownedReceipt.id);
  const beforeSource=playRequests().length;
  await page.waitForTimeout(60);
  assert.equal(playRequests().length,beforeSource);
  await page.locator('#player-apply-source').click();
  const qualityChanged=await waitAccepted(previousSource);
  assert.deepEqual(qualityChanged.source,{kind:'catalogue',ref:'anime-1',release:'release-1',episode:'7',height:720});
  assert.deepEqual(qualityChanged.processing,applied.processing);
  assert.equal(qualityChanged.videoEncoder,applied.videoEncoder);
  assert.deepEqual(qualityChanged.streamEncoding,applied.streamEncoding);
  assert.equal(qualityChanged.startSeconds,73.25);
  assert.equal(await page.evaluate(()=>ownedReceipt.paused&&!desiredPlaying),true);
  assert.equal(await page.evaluate(()=>externalSubtitleCues.length),1);
  record('fullscreen source quality uses active ownership and applied processing despite another browsed title and reset draft');

  await openPanel('source','#player-episodes-toggle');
  const previousEpisode=await page.evaluate(()=>ownedReceipt.id);
  await page.locator('#player-episode-list [data-episode="8"]').click();
  const episodeChanged=await waitAccepted(previousEpisode);
  assert.equal(episodeChanged.source.ref,'anime-1');
  assert.equal(episodeChanged.source.episode,'8');
  assert.equal(episodeChanged.source.height,720);
  assert.equal(episodeChanged.startSeconds,0);
  assert.deepEqual(episodeChanged.processing,applied.processing);
  assert.deepEqual(episodeChanged.streamEncoding,applied.streamEncoding);
  assert.equal(await page.evaluate(()=>externalSubtitleCues.length===0&&externalSubtitleName===''),true);
  assert.equal(await page.evaluate(()=>video===window.fixtureVideo&&document.fullscreenElement?.contains(video)),true);
  record('in-player episode replacement preserves the media element and applied plan while clearing prior local subtitles');

  await openPanel('desktop');
  await page.locator('#player-desktop-content #remote-mute').waitFor();
  const muteBefore=native.muted;
  await page.locator('#player-desktop-content #remote-mute').click();
  await page.waitForFunction(before=>remoteSnapshot?.muted!==before,muteBefore);
  const muteRequest=requests.findLast(row=>row.route==='desktop-action'&&row.body?.command==='mute');
  assert.equal(Object.hasOwn(muteRequest.body,'value'),false);
  assert.equal(muteRequest.body.sourceToken,native.sourceToken);
  assert.equal(native.muted,!muteBefore);
  record('fullscreen PC controls refresh native state and send source-bound mute without an invalid value');

  await page.keyboard.press('Escape');
  if(await page.evaluate(()=>!!document.fullscreenElement)) await page.locator('#fullscreen').click();
  let signalRequested,releaseTitle;
  const titleRequested=new Promise(resolve=>{signalRequested=resolve;});
  const titleReply=new Promise(resolve=>{releaseTitle=resolve;});
  titleResponseGates.set('anime-1',{requested:signalRequested,reply:titleReply});
  try {
    await page.reload();
    await page.locator('#connection[data-state="ready"]').waitFor();
    await page.waitForFunction(()=>details?.ref==='anime-2'&&ownedReceipt&&!ownedReceipt.pending);
    await pausedPosition();
    await page.evaluate(()=>{window.fixtureVideo=video;});
    await enterFullscreen();
    await openPanel('source','#player-episodes-toggle');
    let requestDeadline;
    try {
      await Promise.race([titleRequested,new Promise((_,reject)=>{
        requestDeadline=setTimeout(()=>reject(new Error('Active-source metadata was not requested')),5000);
      })]);
    } finally {clearTimeout(requestDeadline);}
    await page.locator('#player-drawer-close').click();
    if(await page.evaluate(()=>!!document.fullscreenElement)) await page.locator('#fullscreen').click();
    const previousTitle=await page.evaluate(()=>ownedReceipt.id);
    await page.locator('#play').click();
    const replacedTitle=await waitAccepted(previousTitle);
    assert.equal(replacedTitle.source.ref,'anime-2');
    assert.equal(replacedTitle.source.release,'release-2');
    await enterFullscreen();
    await openPanel('source','#player-episodes-toggle');
    await page.waitForFunction(()=>el('player-release')?.value==='release-2');
    releaseTitle();
    await page.waitForTimeout(100);
    assert.equal(await page.locator('#player-release').inputValue(),'release-2');
    assert.equal(await page.locator('#player-release option[value="release-1"]').count(),0);
    assert.equal(await page.evaluate(()=>playing.ref==='anime-2'&&video===window.fixtureVideo),true);
    record('delayed metadata for a retired title cannot overwrite the new active source panel');
  } finally {
    releaseTitle();
    titleResponseGates.delete('anime-1');
  }

  const layouts=[];
  for(const [name,width,height] of [['phone',390,844],['split',694,1024],['portrait',1024,1366],['landscape',1366,1024]]) {
    await page.setViewportSize({width,height});
    await enterFullscreen();
    for(const panel of ['processing','source','tracks']) {
      await openPanel(panel);
      const bounds=await page.locator('#player-more .player-menu').evaluate(node=>{
        const r=node.getBoundingClientRect();
        return {left:r.left,top:r.top,right:r.right,bottom:r.bottom,width:innerWidth,height:innerHeight,scroll:document.documentElement.scrollWidth};
      });
      assert(bounds.left>=-1&&bounds.top>=-1&&bounds.right<=bounds.width+1&&bounds.bottom<=bounds.height+1,name+'/'+panel+' drawer exceeds viewport');
      assert(bounds.scroll<=bounds.width+1,name+'/'+panel+' horizontal overflow');
      if(panel==='processing'){
        await openDisclosure('picture-settings');await openDisclosure('encoding-settings');
        const advanced=page.locator('#encoding-settings .encoding-advanced');
        if(await advanced.getAttribute('open')===null)await advanced.locator('summary').click();
        await page.locator('#reset-encoding').focus();
        const pictureBounds=await page.evaluate(()=>{
          const rect=id=>{const r=el(id).getBoundingClientRect();return {top:r.top,bottom:r.bottom,left:r.left,right:r.right};};
          const slot=el('player-processing-slot'),footer=el('player-apply-settings').closest('.player-apply-settings').getBoundingClientRect();
          return {scroll:rect('player-processing-slot'),last:rect('reset-encoding'),apply:rect('player-apply-settings'),footerTop:footer.top,footerBottom:footer.bottom,scrollTop:slot.scrollTop,scrollHeight:slot.scrollHeight,clientHeight:slot.clientHeight};
        });
        assert(pictureBounds.scroll.bottom<=pictureBounds.footerTop+1,name+' Apply footer must not cover settings');
        assert(pictureBounds.last.top>=pictureBounds.scroll.top-1&&pictureBounds.last.bottom<=pictureBounds.scroll.bottom+1,name+' last advanced action must remain reachable');
        assert(pictureBounds.apply.bottom<=bounds.bottom+1&&pictureBounds.apply.top>=bounds.top-1,name+' Apply must stay inside the drawer');
        bounds.picture=pictureBounds;
      }
      if(panel==='source'){
        assert.equal(await page.locator('#player-source-caption').textContent(),await page.evaluate(()=>playbackLabel()));
        const overflowingRows=await page.locator('#player-episode-list').evaluate(list=>Array.from(list.querySelectorAll('button')).flatMap(button=>{
          const row=button.getBoundingClientRect(),parts=Array.from(button.querySelectorAll('.player-episode-number,.player-episode-name,.player-episode-state')).map(node=>({text:node.textContent,rect:node.getBoundingClientRect()}));
          const outside=parts.some(({rect:r})=>r.left<row.left-1||r.right>row.right+1||r.top<row.top-1||r.bottom>row.bottom+1);
          const overlap=parts.some(({rect:r},index)=>parts.slice(index+1).some(({rect:s})=>Math.min(r.right,s.right)-Math.max(r.left,s.left)>.5&&Math.min(r.bottom,s.bottom)-Math.max(r.top,s.top)>.5));
          return outside||overlap?[{episode:button.dataset.episode,outside,overlap,texts:parts.map(part=>part.text)}]:[];
        }));
        assert.deepEqual(overflowingRows,[],name+' source episode text must fit without overlap');
      }
      assert.equal(await page.evaluate(()=>video===window.fixtureVideo),true);
      layouts.push({name,panel,...bounds});
      await page.screenshot({path:path.join(output,'fullscreen-'+name+'-'+panel+'.png')});
    }
  }
  await page.keyboard.press('Escape');
  if(await page.evaluate(()=>!!document.fullscreenElement)) await page.locator('#fullscreen').click();
  fs.writeFileSync(path.join(output,'fullscreen-layouts.json'),JSON.stringify(layouts,null,2));
  const normalBodyOverflow=await page.evaluate(()=>document.body.style.overflow);
  await page.evaluate(()=>{
    const frame=el('player-frame');
    window.fixtureFullscreenDescriptors=['requestFullscreen','webkitRequestFullscreen'].map(key=>[key,Object.getOwnPropertyDescriptor(frame,key)]);
    for(const [key] of window.fixtureFullscreenDescriptors)Object.defineProperty(frame,key,{configurable:true,value:undefined});
  });
  try {
    await page.locator('#fullscreen').click();
    await page.waitForFunction(()=>el('player-frame').classList.contains('is-immersive')&&document.body.dataset.playerImmersive==='true');
    assert.equal(await page.evaluate(()=>document.fullscreenElement===null),true);
    const immersiveBounds=await page.locator('#player-frame').evaluate(node=>{
      const r=node.getBoundingClientRect();return {left:r.left,top:r.top,right:r.right,bottom:r.bottom,width:innerWidth,height:innerHeight};
    });
    assert(Math.abs(immersiveBounds.left)<=1&&Math.abs(immersiveBounds.top)<=1&&Math.abs(immersiveBounds.right-immersiveBounds.width)<=1&&Math.abs(immersiveBounds.bottom-immersiveBounds.height)<=1,'Immersive fallback must fill the viewport: '+JSON.stringify(immersiveBounds));
    await page.locator('#player-settings-toggle').click();
    await page.locator('#player-panel-processing').waitFor({state:'visible'});
    assert.equal(await page.evaluate(()=>el('player-frame').contains(el('processing-family'))&&video===window.fixtureVideo),true);
    await page.locator('#player-drawer-close').click();
    await page.keyboard.press('Escape');
    await page.waitForFunction(()=>!el('player-frame').classList.contains('is-immersive')&&document.body.dataset.playerImmersive!=='true');
    assert.equal(await page.evaluate(()=>document.body.style.overflow),normalBodyOverflow);
    record('forced unavailable Fullscreen API uses an operable immersive fallback and Escape restores the page');
  } finally {
    await page.evaluate(()=>{
      const frame=el('player-frame');
      for(const [key,descriptor] of window.fixtureFullscreenDescriptors){if(descriptor)Object.defineProperty(frame,key,descriptor);else delete frame[key];}
      delete window.fixtureFullscreenDescriptors;
    });
  }
  record('12 actual Chromium fullscreen panel layouts retain one video across phone, split, portrait and landscape',{count:layouts.length});
  await page.keyboard.press('Escape');
  if(await page.evaluate(()=>!!document.fullscreenElement)) await page.locator('#fullscreen').click();
}

async function run(){
  await new Promise(resolve=>server.listen(0,'127.0.0.1',resolve));origin='http://127.0.0.1:'+server.address().port;
  const engine = option('--engine', 'chromium');
  const browser = engine === 'webkit' ? await webkit.launch({headless:true}) :
    await chromium.launch({executablePath:chrome,headless:true,args:['--no-sandbox']});
  const context=await browser.newContext({viewport:{width:1366,height:1024},deviceScaleFactor:1,locale:'en-GB'});
  const page=await context.newPage();page.on('pageerror',e=>errors.push(e.message));
  const navigate=async route=>{await page.goto(origin+base+route);await page.locator('#connection[data-state="ready"]').waitFor();};
  const assertVisible=async selector=>assert.equal(await page.locator(selector).isVisible(),true,selector+' should be visible');
  try{
    if (process.argv.includes('--responsive-only')) {
      await verifyResponsive(page, navigate, output, record);
      assert.deepEqual(errors, []);
      return;
    }
    if (process.argv.includes('--browse-only')) {
      await navigate('#');
      await browseFilterContracts(page);
      await delayedBrowseFilterContracts(browser);
      assert.deepEqual(errors, []);
      return;
    }
    await navigate('#');await page.locator('#results .card').first().waitFor();await assertVisible('#recent');assert.equal(await page.locator('#nav-home').getAttribute('aria-current'),'page');record('home and real asset initialization');
    await page.waitForFunction(()=>capabilities&&!capabilitiesLoading);
    assert.deepEqual(await page.evaluate(()=>processingSnapshot()),balancedDefault);
    assert.equal(await page.evaluate(()=>localStorage.getItem('mikai-web-processing')),null);
    assert.notDeepEqual(caps.current,caps.defaultSelection);
    record('fresh Web defaults to spatial Balanced without inheriting desktop RIFE or Anime4K');
    await page.locator('#recent-items a').first().focus();const focusedHref=await page.locator('#recent-items a').first().getAttribute('href');
    await page.evaluate(()=>refreshHistory());assert.equal(await page.evaluate(()=>document.activeElement.getAttribute('href')),focusedHref);record('background history refresh retains Home keyboard focus');
    await browseFilterContracts(page);
    await delayedBrowseFilterContracts(browser);
    await page.locator('#results .card').first().click();await page.locator('#title-content:not([hidden])').waitFor();await assertVisible('#title-extras');
    assert.equal(await page.locator('#picture-settings').getAttribute('open'),null);await page.locator('#picture-settings > summary').click();await assertVisible('#processing-family');
    await page.locator('#processing-family').selectOption('standard');assert.equal(await page.locator('#model').inputValue(),'builtin1002');record('switching to AnimeJaNai selects Balanced in the processing disclosure');
    await page.locator('#model').selectOption('builtin1001');
    await page.locator('#anime4k').selectOption('A');
    await page.reload();await page.waitForFunction(()=>capabilities&&!capabilitiesLoading&&details?.ref==='anime-1');
    assert.equal(await page.locator('#model').inputValue(),'builtin1001');
    assert.equal(await page.locator('#anime4k').inputValue(),'A');
    record('explicit saved Web profile and Anime4K survive reload despite the new default');
    await page.locator('#picture-settings > summary').click();
    await page.locator('#reset-processing').click();
    assert.deepEqual(await page.evaluate(()=>processingSnapshot()),balancedDefault);
    await page.reload();await page.waitForFunction(()=>capabilities&&!capabilitiesLoading&&details?.ref==='anime-1');
    assert.deepEqual(await page.evaluate(()=>processingSnapshot()),balancedDefault);
    record('Reset to Balanced removes finishing effects and persists the explicit default');
    await page.getByRole('button',{name:'Mark as watched',exact:true}).click();await page.waitForFunction(()=>document.querySelector('[data-episode="7"]')?.dataset.watched==='true');
    assert.equal(requests.findLast(r=>r.route==='history-action').body.watched,true);record('inactive selected episode watched writes shared JSON history');
    await page.getByRole('button',{name:'Mark as unwatched',exact:true}).click();await page.waitForFunction(()=>document.querySelector('[data-episode="7"]')?.dataset.watched==='false');
    await page.getByRole('button',{name:'Prefer this release team',exact:true}).click();await page.waitForTimeout(80);assert.equal(requests.findLast(r=>r.route==='favourite-action').body.teamSlug,'team-one');record('preferred release team uses desktop store');
    assert.equal(await page.locator('#favorite-release').getAttribute('aria-pressed'),'true');
    await page.locator('#favorite-release').click();await page.waitForFunction(()=>document.querySelector('#favorite-release')?.getAttribute('aria-pressed')==='false');
    favouriteDelay=350;await page.locator('#favorite-release').click();await page.evaluate(()=>go('#title/anime-2'));await page.waitForFunction(()=>details?.ref==='anime-2'&&!document.querySelector('#title-content').hidden);await page.waitForTimeout(450);favouriteDelay=0;assert.equal(await page.locator('#favorite-release').getAttribute('aria-pressed'),'false');
    await page.evaluate(()=>go('#title/anime-1'));await page.waitForFunction(()=>details?.ref==='anime-1'&&!document.querySelector('#title-content').hidden);favorite=null;await page.locator('#favorite-release').focus();await page.evaluate(()=>refreshFavourite());assert.equal(await page.locator('#favorite-release').getAttribute('aria-pressed'),'false');assert.equal(await page.evaluate(()=>document.activeElement.id),'favorite-release');record('favorite writes cannot alter another title and desktop refresh preserves focus');

    favouriteReleaseFixture = true;
    favorite = {provider:'moonanime',teamSlug:'TEAM-TWO',releaseId:'stale-hint'};
    await page.evaluate(() => {storage.remove("mikai-release:anime-1"); navigate(true);});
    await page.waitForFunction(() => release.value === 'release-preferred');
    await page.evaluate(() => {storage.write("mikai-release:anime-1", "release-1"); navigate(true);});
    await page.waitForFunction(() => release.value === 'release-1');
    favouriteReleaseFixture = false;
    await page.evaluate(() => {storage.remove("mikai-release:anime-1"); navigate(true);});
    await page.waitForFunction(() => details?.releases?.length === 1 && release.value === 'release-1');
    favorite = null;
    record('fresh title uses a later PC favourite, while local selection and stale favourite fallback remain valid');

    await page.getByRole('button',{name:'Open on PC',exact:true}).click();await page.waitForTimeout(80);assert.equal(requests.findLast(r=>r.route==='desktop-action').body.action,'title');record('title handoff sends explicit desktop action');
    await page.getByRole('button',{name:'Add to my list',exact:true}).click();await page.locator('dialog select[name="status"]').waitFor();
    await page.locator('dialog select[name="status"]').selectOption('completed');await page.locator('dialog input[name="episodes"]').fill('28');await page.locator('dialog select[name="score"]').selectOption('9.5');await page.locator('dialog textarea[name="note"]').fill('Excellent ending.');await page.locator('dialog button[type="submit"]').click();
    await page.locator('dialog').waitFor({state:'detached'});const listWrite=requests.findLast(r=>r.route==='account-action'&&r.body.action==='list.put');assert.deepEqual(listWrite.body.payload,{status:'completed',episodes:28,score:9.5,note:'Excellent ending.'});record('account list editor sends verified field names and numeric values');
    await page.getByRole('button',{name:'Add to my list',exact:true}).click();await page.locator('dialog select[name="status"]').waitFor();await page.locator('dialog select[name="status"]').selectOption('paused');await page.locator('dialog .editor-advanced summary').click();await page.locator('dialog input[name="startedAt"]').fill('2026-11-01');await page.locator('dialog input[name="finishedAt"]').fill('2026-12-01');await page.locator('dialog input[name="rewatches"]').fill('2');await page.locator('dialog button[type="submit"]').click();await page.locator('dialog').waitFor({state:'detached'});
    const dated=requests.findLast(r=>r.route==='account-action'&&r.body.action==='list.put').body.payload;assert.equal(dated.status,'paused');assert.equal(dated.startedAt,'2026-11-01');assert.equal(dated.finishedAt,'2026-12-01');assert.equal(dated.rewatches,2);record('documented hold status, dates and rewatches');
    accountEntry={status:'completed',episodes:12,score:9,rewatching:false,note:'A quiet story.',startedAt:'2026-11-01'};
    await page.getByRole('button',{name:'Add to my list',exact:true}).click();
    await page.locator('dialog textarea[name="note"]').fill('Note only');
    await page.locator('dialog .editor-advanced summary').click();
    await page.locator('dialog input[name="startedAt"]').fill('');
    await page.locator('dialog button[type="submit"]').click();
    await page.locator('dialog').waitFor({state:'detached'});
    assert.deepEqual(requests.findLast(r=>r.route==='account-action'&&r.body.action==='list.put').body.payload,{note:'Note only'});
    await page.getByRole('button',{name:'Add to my list',exact:true}).click();
    await page.locator('dialog textarea[name="note"]').fill('Kept draft');
    await page.locator('dialog .editor-advanced summary').click();
    await page.locator('dialog').getByRole('button',{name:'Record a rewatch',exact:true}).click();
    await page.locator('dialog').getByText('Rewatch in progress',{exact:true}).waitFor();
    assert.equal(await page.locator('dialog input[name="episodes"]').inputValue(),'0');
    assert.equal(await page.locator('dialog textarea[name="note"]').inputValue(),'Kept draft');
    await page.locator('dialog').getByRole('button',{name:'Clear rewatch',exact:true}).click();
    await page.waitForFunction(()=>document.querySelector('dialog input[name="episodes"]')?.value==='12');
    await page.locator('dialog').getByRole('button',{name:'Close',exact:true}).click();
    accountEntry={status:'watching',episodes:6,score:8.5,note:'A quiet story.'};
    record('note-only write and rewatch reconciliation keep unrelated fields');
    accountEntryStatus=403;const beforeDenied=requests.filter(r=>r.route==='account-action').length;await page.getByRole('button',{name:'Add to my list',exact:true}).click();await page.locator('dialog').getByText('This account section is unavailable. Check the account permissions on your PC.',{exact:true}).waitFor();assert.equal(await page.locator('dialog button[type="submit"]').count(),0);assert.equal(requests.filter(r=>r.route==='account-action').length,beforeDenied);await page.locator('dialog').getByRole('button',{name:'Close',exact:true}).click();
    accountEntryStatus=404;await page.getByRole('button',{name:'Add to my list',exact:true}).click();await page.locator('dialog select[name="status"]').waitFor();assert.equal(await page.locator('dialog select[name="status"]').inputValue(),'planned');assert.equal(await page.locator('dialog input[name="episodes"]').inputValue(),'0');await page.locator('dialog').getByRole('button',{name:'Close',exact:true}).click();accountEntryStatus=200;record('account editor distinguishes a missing entry from a denied read without overwriting defaults');
    await navigate('#library?tab=history');await page.locator('.history-card').first().waitFor();assert.equal(await page.locator('.history-card').count(),2);record('library includes history older than recent-title window');
    await navigate('#library?tab=links');await page.locator('.link-history-row').waitFor();await page.getByRole('button',{name:'Open on PC',exact:true}).click();await page.waitForTimeout(80);assert.equal(requests.findLast(r=>r.route==='desktop-action').body.action,'media');record('desktop URL history and handoff');
    await navigate('#library?tab=desktop');await page.locator('#remote-play').waitFor();await page.locator('#remote-play').click();await page.waitForTimeout(120);assert.equal(requests.findLast(r=>r.route==='desktop-action').body.command,'pause');
    await page.locator('#remote-position').evaluate(node=>{node.value='712';node.dispatchEvent(new Event('change',{bubbles:true}));});await page.waitForTimeout(120);const seek=requests.findLast(r=>r.route==='desktop-action'&&r.body.command==='seek');assert.equal(seek.body.sourceToken,'fixture-native-1');assert.equal(seek.body.value,712);record('desktop transport binds command to active source token');
    await page.waitForFunction(()=>!remoteCommandPending);await page.locator('#remote-mute').click();await page.waitForFunction(()=>remoteSnapshot?.muted===true);const nativeMute=requests.findLast(r=>r.route==='desktop-action'&&r.body.command==='mute');assert.equal(Object.hasOwn(nativeMute.body,'value'),false);record('desktop mute obeys the native command schema');
    for(const view of ['ongoing','updates','schedule','teams','characters','people','collections','blog','licenses','posters']){await navigate('#explore/'+view);await page.locator('.explore-results:not([aria-busy])').waitFor();assert(!(await page.locator('.explore-results').innerText()).includes('could not be loaded'),view);}
    record('all ten discovery routes render data or a supported query entry point');
    await navigate('#explore/licenses');await page.getByText('Licensed Studio',{exact:true}).waitFor();assert.equal(await page.locator('.explore-results a[href="#title/1001"]').count(),1);
    await navigate('#explore/posters');await page.locator('.artwork-button img').waitFor();assert((await page.locator('.artwork-button').getAttribute('aria-label')).includes(names[0]));assert.equal(await page.locator('.explore-results a[href="#title/1001"]').count(),1);record('raw licence and nested poster fields render with canonical anime links');
    for(const [route,selector,text]of [['#entity/anime/anime-1?section=staff','a[href="#entity/person/501"]','Director'],['#entity/character/301?section=voices','a[href="#entity/person/501"]','Japanese'],['#entity/character/301?section=anime','a[href="#title/1001"]',names[0]],['#entity/person/501?section=staff','a[href="#title/1001"]','Director'],['#entity/person/501?section=voices','a[href="#title/1001"]','Frieren']]){
      await navigate(route);await page.locator('.entity-section '+selector).waitFor();assert((await page.locator('.entity-section').innerText()).includes(text));assert(!(await page.locator('.entity-section').innerText()).includes('[object Object]'));
    }record('real grouped staff and voice-cast shapes produce working entity and anime links');
    await navigate('#explore/characters');await page.locator('.feature-search input').fill('Fr');await page.locator('.feature-search button').click();await page.locator('.entity-card').waitFor();assert(requests.some(r=>r.route==='characters'&&r.query.q==='Fr'));
    await navigate('#explore/people');await page.locator('.person-lookup input').fill('director');await page.locator('.person-lookup button').click();await page.locator('.entity-section').waitFor();assert.equal(requests.some(r=>r.route==='people'),false);record('character search and person lookup respect live API boundaries');
    await navigate('#entity/blog/new-season?section=overview');await page.locator('.article-body').waitFor();assert.equal(await page.evaluate(()=>window.fixtureUnsafe),undefined);assert.equal(await page.locator('.article-body script,.article-body iframe,.article-body a[href^="javascript:"]').count(),0);record('article rendering removes executable HTML and unsafe links');
    await navigate('#explore/blog');
    await page.locator('.entity-card[href="#entity/blog/new-season"]').click();
    await page.locator('.article-body').waitFor();
    assert.equal(requests.findLast(r=>r.route==='blog-post').query.slug,'new-season');
    await page.getByRole('heading',{name:'Fixture heading',exact:true}).waitFor();
    assert.equal(await page.locator('.article-body strong').innerText(),'with emphasis');
    assert.equal(await page.getByRole('link',{name:'Fixture link',exact:true}).getAttribute('href'),'https://example.invalid/journal');
    await navigate('#entity/anime/anime-1?section=comments');
    await page.locator('.comment-card').first().waitFor();
    assert.equal(await page.getByText('Fixture plot twist',{exact:true}).isVisible(),false);
    await page.getByRole('button',{name:'Reveal spoiler',exact:true}).click();
    await page.getByText('Fixture plot twist',{exact:true}).waitFor();
    const replyRequests=requests.filter(r=>r.route==='comment-replies').length;
    await page.locator('.comment-replies summary').click();
    await page.getByText('Agreed.',{exact:true}).waitFor();
    assert.equal(requests.filter(r=>r.route==='comment-replies').length,replyRequests);
    record('blog slug, accessible spoiler reveal, and inline discussion replies');
    await navigate('#library?tab=collections');await page.getByRole('button',{name:'New collection',exact:true}).waitFor();await page.getByRole('button',{name:'New collection',exact:true}).click();await page.locator('dialog input[name="name"]').fill('Quiet favorites');await page.locator('dialog button[type="submit"]').click();await page.locator('dialog').waitFor({state:'detached'});assert.equal(requests.findLast(r=>r.route==='account-action'&&r.body.action==='collection.create').body.payload.name,'Quiet favorites');record('collection creation payload');
    await navigate('#library?tab=collection&id=41');await page.getByRole('button',{name:'Reorder titles',exact:true}).waitFor();await page.getByRole('button',{name:'Reorder titles',exact:true}).click();await page.locator('dialog .link-history-row').first().waitFor();await page.locator('dialog .link-history-row').first().locator('[data-direction="moveDown"]').click();await page.locator('dialog').getByRole('button',{name:'Save',exact:true}).click();await page.locator('dialog').waitFor({state:'detached'});const reordered=requests.findLast(r=>r.route==='account-action'&&r.body.action==='collection.reorder');assert.equal(reordered.body.id,'41');assert.deepEqual(reordered.body.payload,{animeIds:[1002,1001]});record('collection order sends all numeric anime IDs and the numeric collection ID');
    await navigate('#library?tab=subscriptions');await page.locator('.history-card').first().waitFor();assert.equal(await page.locator('.history-card a[href="#title/1001"]').count(),1);await page.getByRole('button',{name:'Edit',exact:true}).click();await page.locator('dialog select[name="kind"]').waitFor();assert.equal(await page.locator('dialog select[name="kind"]').inputValue(),'sub');assert.equal(await page.locator('dialog input[name="teams"]').inputValue(),'t_108');await page.locator('dialog select[name="kind"]').selectOption('voice');await page.locator('dialog button[type="submit"]').click();await page.locator('dialog').waitFor({state:'detached'});assert.deepEqual(requests.findLast(r=>r.route==='account-action'&&r.body.action==='subscription.put').body.payload,{kind:'voice',allTeams:false,teams:['t_108']});record('nested subscription response preserves kind and team choices');
    await navigate('#library?tab=saved-collections');await page.getByText('Collection unavailable',{exact:true}).waitFor();assert.equal(await page.locator('.collection-card a[href*="12"]').count(),0);assert.equal(await page.locator('.collection-card a[href*="41"]').count(),1);record('unavailable saved collection is visible without a broken link');
    await navigate('#library?tab=notifications');await page.getByRole('button',{name:'Mark all as read',exact:true}).waitFor();await page.getByRole('button',{name:'Mark all as read',exact:true}).click();await page.waitForTimeout(100);assert.deepEqual(requests.findLast(r=>r.route==='account-action'&&r.body.action==='notifications.read').body.payload,{all:true});assert((await page.locator('.notification-list').innerText()).includes('Your library is ready.'));assert((await page.locator('.notification-list').innerText()).toLowerCase().includes('episodes: 8'));assert.equal(await page.locator('.notification-card a[href="#entity/collection/41?section=comments"]').count(),1);record('notification typed content and mark-read payload');
    await navigate('#library?tab=preferences');await page.locator('select[name="theme"]').waitFor();await page.locator('select[name="theme"]').selectOption('light');assert.equal(await page.locator('html').getAttribute('data-theme'),'light');await page.reload();await page.locator('select[name="theme"]').waitFor();assert.equal(await page.locator('html').getAttribute('data-theme'),'light');record('theme preference survives reload');
    await page.locator('select[name="theme"]').selectOption('dark');
    await navigate('#title/anime-1');await page.locator('#title-content:not([hidden])').waitFor();await page.locator('#play').click();await page.waitForFunction(()=>ownedReceipt&&!ownedReceipt.pending);
    await page.evaluate(()=>{pollController?.abort();setPreparing(false);seekTarget=73.25;desiredPlaying=false;ownedReceipt.paused=true;rememberReceipt(ownedReceipt);placeSession();screen.hidden=false;el('now-playing').textContent=playbackLabel();window.fixtureVideo=video;updateTransport();});
    await page.locator('#player-more > summary').click();await page.keyboard.press('Escape');assert.equal(await page.locator('#player-more').getAttribute('open'),null);assert.equal(await page.evaluate(()=>document.activeElement===document.querySelector('#player-more > summary')),true);
    await page.locator('#player-more > summary').click();await page.locator('#player-drawer-backdrop').click({position:{x:20,y:100}});assert.equal(await page.locator('#player-more').getAttribute('open'),null);record('player options dismiss with Escape and the outside backdrop');
    for(const width of [390,694,1024,1366]){await page.setViewportSize({width,height:1024});await page.locator('#player-minimize').click();assert.equal(await page.locator('#watch-dock').getAttribute('data-player-size'),'compact');assert.equal(await page.evaluate(()=>document.querySelector('#video')===window.fixtureVideo),true);const r=await page.locator('#watch-dock').boundingBox();assert(r.x>=0&&r.x+r.width<=width+1);await page.locator('#player-minimize').click();assert.equal(await page.locator('#watch-dock').getAttribute('data-player-size'),'full');}
    record('compact player event integration preserves the same video at four screen widths');
    await page.evaluate(()=>{const descriptor=Object.getOwnPropertyDescriptor(document,'pictureInPictureEnabled'),webkit=video.webkitSupportsPresentationMode;let ready=false;Object.defineProperty(document,'pictureInPictureEnabled',{configurable:true,value:false});video.webkitSupportsPresentationMode=()=>ready;try{updatePresentationControls();if(!el('pip').hidden)throw new Error('Unsupported PiP shown');ready=true;video.dispatchEvent(new Event('loadedmetadata'));if(el('pip').hidden)throw new Error('PiP support was not refreshed for new source');}finally{if(descriptor)Object.defineProperty(document,'pictureInPictureEnabled',descriptor);else delete document.pictureInPictureEnabled;if(webkit)video.webkitSupportsPresentationMode=webkit;else delete video.webkitSupportsPresentationMode;updatePresentationControls();}});record('media-specific WebKit presentation capability refreshes after metadata');
    await page.evaluate(async()=>{let release;const importing=importSubtitles({name:'old-source.vtt',size:100,text:()=>new Promise(resolve=>{release=resolve;})});clearExternalSubtitles();release('WEBVTT\n\n00:00.000 --> 00:05.000\nOld source');await importing;if(externalSubtitleCues.length||externalSubtitleName)throw new Error('Stale subtitle import crossed source boundary');});record('delayed subtitle import cannot cross a cleared source boundary');
    await page.evaluate(async()=>{const descriptor=Object.getOwnPropertyDescriptor(navigator,'wakeLock');let finish,count=0,releases=0,paused=false;Object.defineProperty(video,'paused',{configurable:true,get:()=>paused});Object.defineProperty(navigator,'wakeLock',{configurable:true,value:{request:()=>{count++;return new Promise(resolve=>{finish=resolve;});}}});try{const pending=holdScreenAwake();await holdScreenAwake();if(count!==1)throw new Error('Duplicate wake request');paused=true;releaseScreenWakeLock();finish({release:async()=>{releases++;},addEventListener(){}});await pending;if(releases!==1||screenWakeLock)throw new Error('Stale screen wake lock survived pause');}finally{delete video.paused;if(descriptor)Object.defineProperty(navigator,'wakeLock',descriptor);else delete navigator.wakeLock;}});record('pending screen-wake request is unique and released after pause');

    await fullscreenContracts(page);
    const stoppedOwner=await page.evaluate(()=>ownedReceipt.id);
    await page.locator('#stop').click();await page.locator('#watch-dock').waitFor({state:'hidden'});
    assert(requests.some(row=>row.route==='stop'&&row.method==='POST'&&row.query.id===stoppedOwner&&row.body===null));
    assert.equal(webPlayback,null);assert(retiredWebRequests.has(stoppedOwner));
    record('Stop uses the production query-based owner request and retires the synthetic stream');
    await providerContinuityContracts(page, navigate);
    await capabilityRaceContracts(browser);
    await failedGenerationContracts(page, navigate);
    const layouts=[];
    for(const [name,width,height]of [['phone',390,844],['phone-wide',430,932],['split',694,1024],['ipad-portrait',1024,1366],['ipad-landscape',1366,1024]]){
      await page.setViewportSize({width,height});
      for(const [view,route]of [['home','#'],['library','#library?tab=history'],['title','#title/anime-1'],['desktop','#library?tab=desktop']]){
        await navigate(route);await page.waitForTimeout(160);
        const geometry=await page.evaluate(()=>({width:innerWidth,scroll:document.documentElement.scrollWidth,nav:Array.from(document.querySelectorAll('#app-navigation a')).map(n=>({width:n.getBoundingClientRect().width,height:n.getBoundingClientRect().height})),unlabelled:Array.from(document.querySelectorAll('button')).filter(n=>!n.hidden&&n.getClientRects().length&&!n.textContent.trim()&&!n.getAttribute('aria-label')&&!n.getAttribute('title')).length}));
        assert(geometry.scroll<=width+1,`${name}/${view} overflow: ${geometry.scroll}`);assert.equal(geometry.unlabelled,0,`${name}/${view} empty button labels`);if(width<700)for(const button of geometry.nav)assert(button.height>=44&&button.width>=44);
        layouts.push({name,view,width,height,...geometry});await page.screenshot({path:path.join(output,name+'-'+view+'.png'),fullPage:true});
      }
    }
    fs.writeFileSync(path.join(output,'layouts.json'),JSON.stringify(layouts,null,2));record('20 phone/split-view/iPad functional page layouts',{count:layouts.length});
    await verifyResponsive(page, navigate, output, record);
    await page.setViewportSize({width:390,height:844});await navigate('#title/anime-1');await page.locator('#title-content:not([hidden])').waitFor();await page.locator('#language').click();await page.waitForTimeout(60);assert.equal(await page.locator('html').getAttribute('lang'),'uk');await page.screenshot({path:path.join(output,'phone-uk-title.png'),fullPage:true});
    await page.getByRole('button',{name:'До мого списку',exact:true}).click();await page.locator('dialog select[name="status"]').waitFor();const dialogGeometry=await page.locator('dialog').evaluate(node=>({width:node.getBoundingClientRect().width,height:node.getBoundingClientRect().height,scroll:node.scrollHeight,window:innerHeight}));assert(dialogGeometry.width<=390);assert(dialogGeometry.height<=844);await page.keyboard.press('Escape');await page.locator('dialog').waitFor({state:'detached'});record('Ukrainian phone dialog fits viewport and closes by keyboard');
    assert.deepEqual(errors,[]);
    for(const [name,digests] of servedAssets)assert.equal(digests.size,1,'Asset changed during fixture: '+name);
    record('no browser errors, unexpected fixture routes or mixed asset revisions');
  }catch(error){
    const playerFullscreen=await page.evaluate(()=>!!document.fullscreenElement||document.body.dataset.playerImmersive==='true').catch(()=>false);
    await page.screenshot({path:path.join(output,'failure.png'),fullPage:!playerFullscreen}).catch(()=>{});
    const state=await page.evaluate(()=>({
      activeElement:{id:document.activeElement?.id,tag:document.activeElement?.tagName,panel:document.activeElement?.dataset?.playerPanel},
      fullscreen:document.fullscreenElement?.id||null,immersive:document.body.dataset.playerImmersive,
      drawerOpen:document.getElementById('player-more')?.open,
      tabs:Array.from(document.querySelectorAll('[data-player-panel]')).map(node=>({id:node.id,panel:node.dataset.playerPanel,selected:node.getAttribute('aria-selected'),tabindex:node.tabIndex})),
      playing:typeof playing==='undefined'?null:playing,
      preparing:typeof preparing==='undefined'?null:preparing,
      pending:typeof ownedReceipt==='undefined'?null:ownedReceipt?.pending
    })).catch(()=>null);
    fs.writeFileSync(path.join(output,'failure-state.json'),JSON.stringify(state,null,2));
    fs.writeFileSync(path.join(output,'failure.txt'),error.stack);
    throw error;
  }
  finally{fs.writeFileSync(path.join(output,'result.json'),JSON.stringify({type:'synthetic-ui-contracts',assets:Object.fromEntries(Array.from(servedAssets,([name,digests])=>[name,Array.from(digests)])),results,errors,requests},null,2));await browser.close();await new Promise(resolve=>server.close(resolve));}
}
run().catch(error=>{console.error(error.stack);process.exitCode=1;server.close();});
