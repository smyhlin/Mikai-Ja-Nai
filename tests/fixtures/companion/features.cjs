#!/usr/bin/env node
'use strict';
// UI/HTTP contract fixture. Every account/desktop response is synthetic; this
// never opens the user's session or writes to a real account. Real media and
// the C++ adapters have independent fixtures.
const fs = require('node:fs');
const path = require('node:path');
const http = require('node:http');
const assert = require('node:assert/strict');
const repo = path.resolve(__dirname, '../../..');
const {chromium} = require(path.join(repo, 'build/browser-driver/node_modules/playwright-core'));
const option = (name, fallback) => { const index = process.argv.indexOf(name); return index < 0 ? fallback : process.argv[index + 1]; };
const output = path.resolve(option('--output', path.join(repo, 'build/web-overhaul-features')));
const chrome = option('--chrome', '/opt/google/chrome/chrome');
fs.mkdirSync(output, {recursive: true});
const assets = path.join(repo, 'src/app/companion');
const base = '/fixture/';
const names = ['Frieren: Beyond Journey’s End', 'The Apothecary Diaries', 'A Place Further Than the Universe', 'Violet Evergarden', 'Delicious in Dungeon', 'Mushishi', 'A Silent Voice', 'Оповідь про пригоди, які не закінчуються'];
const requests = [], results = [], errors = [];
let origin;
const histories = new Map([['anime-1', {current:'7',watched:['1','2','3'],offsets:{'7':384},durations:{'7':1422}}], ['anime-old',{current:'2',watched:['1'],offsets:{'2':78},durations:{'2':1200}}]]);
let favorite = null;
let favouriteDelay = 0;
let accountEntryStatus = 200;
let notificationsRead = false;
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
const caps = {schema:'mikai.companion.capabilities/1',revision:'fixture-revision',families:[{id:'none',status:'selectable'},{id:'standard',status:'selectable'}],backends:[{id:'tensorrt',label:'TensorRT'}],selections:[{id:'1001',family:'standard',label:'Quality',category:'builtin',backends:[{id:'tensorrt',status:'selectable'}],stages:[]}],anime4k:[{id:'A',label:'A',status:'selectable'}],current:{family:'none',selectionId:'',backend:null,anime4kId:'',anime4kScale:2}};
function title(ref) { return {...summary(ref==='anime-1'?1:2),ref,description:'An evocative journey across distant landscapes. A deliberately long synopsis checks readable line lengths and wrapping on every screen.',original:'Sousou no Frieren',studio:'Madhouse',source:'Manga',country:'JP',ageRating:'PG-13',episodes:{total:28,aired:28,localized:28,durationMin:24},scores:{mikai:9.2,mal:9.1},genres:metadata.genres,tags:metadata.tags,relations:[{kind:'sequel',anime:summary(2)}],similar:[summary(3),summary(4)],history:histories.get(ref)||{},favourite:ref==='anime-1'?favorite:null,releases:[{id:'release-1',name:'Ukrainian · Studio release',kind:'voice',teams:[{id:42,slug:'team-one',name:'Team One'}],providers:['ashdi'],episodes:Array.from({length:28},(_,i)=>({number:String(i+1),label:'Episode '+(i+1),kind:'episode'}))}]}; }
function api(route, query, body) {
  if (route==='metadata') return metadata;
  if (route==='capabilities') return caps;
  if (route==='search'||route==='popular'||route==='ongoing') return pageResult(Array.from({length:query.get('genres')?3:12},(_,i)=>summary(i+1)),2);
  if (route==='title') return title(query.get('ref'));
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
    if(body.action==='player'){assert.equal(body.sourceToken,native.sourceToken);if(body.command==='pause')native.playing=false;if(body.command==='play')native.playing=true;if(body.command==='seek')native.position=body.value;if(body.command==='volume')native.volume=body.value;if(body.command==='rate')native.rate=body.value;}
    return {accepted:true};
  }
  if(route==='url-history')return {items:['https://example.invalid/long-video-title-with-lots-of-detail.m3u8']};
  if(route==='url-history-action')return {items:[]};
  if(route==='random')return title('anime-2');
  if(route==='updates')return pageResult([{anime:summary(1),episode:7,teamName:'Team One',publishedAt:'2026-12-01T08:00:00Z'}]);
  if(route==='schedule')return {days:{monday:[{anime:summary(1),episode:7,airing:'2026-12-01T19:00:00Z'}],tuesday:[{anime:summary(2),episode:4,airing:'2026-12-02T20:00:00Z'}]}};
  if(route==='teams')return pageResult([{ref:'team-one',id:42,name:'Team One',description:'Ukrainian translation and dubbing.',poster:origin+'/art/2.svg',hasVoice:true,hasSubs:true,animeCount:24}]);
  if(route==='team')return {ref:'team-one',id:42,name:'Team One',description:'Ukrainian translation and dubbing.'};
  if(route==='characters')return wrapped({items:[rawCharacter()],page:1,pages:1});
  if(route==='character')return wrapped({...rawCharacter(),description:'An elven mage.',anime:[{id:1001,slug:'series-1',name:'Frieren',nameEn:names[0],role:'main'}]});
  if(route==='people')return wrapped({items:[{ref:'director',name:'Keiichirō Saitō',description:'Director.',image:origin+'/art/3.svg'}],page:1,pages:1});
  if(route==='person')return wrapped({...rawPerson(),biography:'Director.'});
  if(route==='collections')return wrapped({items:[{id:41,name:'Quiet journeys',description:'Stories that take their time.',covers:[{poster:rawAnime(4).images.poster}],animeCount:2}],page:1,pages:1});
  if(route==='collection')return wrapped({ref:'quiet',name:'Quiet journeys',description:'Stories that take their time.'});
  if(route==='blog')return wrapped({items:[{slug:'new-season',title:'A new season',excerpt:'Notes from the community.',publishedAt:'2026-12-01'}],page:1,pages:1});
  if(route==='blog-post')return wrapped({slug:'new-season',title:'A new season',content:'<p>Verified article text <strong>with emphasis</strong>.</p><script>window.fixtureUnsafe=true</script><iframe src="https://bad.invalid"></iframe><a href="javascript:alert(1)">Unsafe link</a>'});
  if(route==='character-anime')return pageResult([{id:1001,slug:'series-1',name:names[0],nameEn:names[0],year:2023,format:'TV',role:'main'}]);
  if(route.endsWith('-anime'))return pageResult([rawAnime(1),rawAnime(2)]);
  if(route.endsWith('-characters'))return pageResult([{character:rawCharacter(),role:'main'}]);
  if(route==='anime-staff')return wrapped([{category:'production',items:[{person:rawPerson(),roles:[{slug:'director',en:'Director',ua:'Режисер',category:'production'}]}]}]);
  if(route==='character-voices')return wrapped([{language:'ja',actors:[{person:rawPerson(),animeIds:[1001]}]}]);
  if(route==='person-voices')return pageResult([{anime:rawAnime(1),character:rawCharacter(),role:'main',language:'ja'}]);
  if(route==='person-staff')return pageResult([{anime:rawAnime(1),roles:[{slug:'director',en:'Director',ua:'Режисер'}]}]);
  if(route.endsWith('-comments'))return wrapped({items:[{id:1,author:{name:'Viewer'},text:'A thoughtful episode.',repliesCount:1,createdAt:'2026-12-01T09:00:00Z'}]});
  if(route==='comment-replies')return wrapped({items:[{id:2,author:{name:'Another viewer'},text:'Agreed.',createdAt:'2026-12-01T09:10:00Z'}]});
  if(route==='licenses')return wrapped({items:[{anime:rawAnime(1),licensedBy:'Licensed Studio',link:'https://example.invalid/license',type:'anime',uaDub:true,uaSubs:false,updatedAt:'2026-12-01'}]});
  if(route==='posters')return wrapped({items:[{anime:rawAnime(1),poster:{id:81,author:'Poster artist',images:{medium:{webp:origin+'/art/1.svg'}}}}]});
  if(route==='translit-systems')return wrapped(['national','simple']);
  if(route==='transliterate')return wrapped({text:'Pryvit'});
  if(route==='account'){
    const section=query.get('section');
    if(section==='entry')return wrapped({anime:summary(1),status:'watching',episodes:6,score:8.5,note:'A quiet story.'});
    if(section==='subscription')return wrapped({subscribed:true,fromList:false,subscription:{kind:'sub',allTeams:false,teams:['t_108'],anime:rawAnime(1)}});
    if(section==='collection')return wrapped({id:41,uid:'not-an-api-id',name:'Favorites',description:'The keepers.',visibility:'private',icon:'heart',linkEnabled:false,spoiler:false});
    if(section==='collections')return wrapped({items:[{id:41,uid:'not-an-api-id',name:'Favorites',description:'The keepers.',visibility:'private',animeCount:2}],page:1,pages:1});
    if(section==='saved-collections')return wrapped({items:[{available:true,collection:{id:41,name:'Shared collection',animeCount:2}},{available:false,collection:null,id:12,savedAt:'2026-11-20'}],page:1,pages:1});
    if(section==='collection-anime')return wrapped({items:collectionIds.map((id,position)=>({anime:rawAnime(id-1000),position,note:'',addedAt:'2026-12-01'})),page:1,pages:1,total:collectionIds.length});
    if(section==='notifications')return wrapped({items:[{id:9,type:'newEpisode',newEpisode:{episodes:[8],voiceEpisodes:[8],team:{name:'Team One'},anime:rawAnime(1)},read:notificationsRead,createdAt:'2026-12-01T09:00:00Z'},{id:10,type:'system',system:'Your library is ready.',read:notificationsRead},{id:11,type:'collectionComment',entityType:'collection',entityId:41,read:true}]});
    if(section==='subscriptions')return wrapped({items:[{anime:rawAnime(1),subscription:{kind:'sub',allTeams:false,teams:['t_108']}}],page:1,pages:1});
    return wrapped({items:[{anime:rawAnime(1),status:'watching',episodes:6,score:8.5,note:'A quiet story.'}],page:1,pages:1});
  }
  if(route==='account-action'){if(body.action==='notifications.read')notificationsRead=true;if(body.action==='collection.reorder')collectionIds=body.payload.animeIds;return wrapped({ok:true});}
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
      const value=api(route,url.searchParams,body);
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
    if(!['index.html','app.js','app.css','hls.js'].includes(relative)){res.writeHead(404);res.end();return;}
    res.writeHead(200,{'Content-Type':relative.endsWith('.js')?'text/javascript':relative.endsWith('.css')?'text/css':'text/html','Cache-Control':'no-store'});fs.createReadStream(path.join(assets,relative)).pipe(res);
  }catch(error){errors.push('server: '+error.message);res.writeHead(400,{'Content-Type':'application/json'});res.end(JSON.stringify({error:'invalidRequest'}));}
});
function record(name,data={}){results.push({name,pass:true,...data});console.log('PASS '+name);}
async function run(){
  await new Promise(resolve=>server.listen(0,'127.0.0.1',resolve));origin='http://127.0.0.1:'+server.address().port;
  const browser=await chromium.launch({executablePath:chrome,headless:true,args:['--no-sandbox']});
  const context=await browser.newContext({viewport:{width:1366,height:1024},deviceScaleFactor:1,locale:'en-GB'});
  const page=await context.newPage();page.on('pageerror',e=>errors.push(e.message));
  const navigate=async route=>{await page.goto(origin+base+route);await page.locator('#connection[data-state="ready"]').waitFor();};
  const assertVisible=async selector=>assert.equal(await page.locator(selector).isVisible(),true,selector+' should be visible');
  try{
    await navigate('#');await page.locator('#results .card').first().waitFor();await assertVisible('#recent');assert.equal(await page.locator('#nav-home').getAttribute('aria-current'),'page');record('home and real asset initialization');
    await page.locator('#recent-items a').first().focus();const focusedHref=await page.locator('#recent-items a').first().getAttribute('href');
    await page.evaluate(()=>refreshHistory());assert.equal(await page.evaluate(()=>document.activeElement.getAttribute('href')),focusedHref);record('background history refresh retains Home keyboard focus');
    await page.locator('#nav-browse').click();await page.waitForURL('**/#browse?');await page.locator('#catalogue-filters > summary').click();
    await page.locator('details.filter-section').filter({has:page.locator('input[name="genres"]')}).locator('summary').click();
    await page.locator('input[name="genres"][value="fantasy"]').check();await page.locator('.filter-form button[type="submit"]').click();
    await page.waitForFunction(()=>document.querySelector('#results .card') && location.hash.includes('genres=fantasy'));
    await page.waitForTimeout(120);assert(requests.some(r=>r.route==='search'&&r.query.genres==='fantasy'));assert.equal(await page.locator('#results .card').count(),3);record('filter UI passes canonical genre and URL state');
    await page.locator('#results .card').first().click();await page.locator('#title-content:not([hidden])').waitFor();await assertVisible('#title-extras');
    assert.equal(await page.locator('#picture-settings').getAttribute('open'),null);await page.locator('#picture-settings > summary').click();await assertVisible('#processing-family');
    await page.locator('#processing-family').selectOption('standard');assert.equal(await page.locator('#model').inputValue(),'1001');record('native processing selection remains functional in disclosure');
    await page.getByRole('button',{name:'Mark as watched',exact:true}).click();await page.waitForFunction(()=>document.querySelector('[data-episode="7"]')?.dataset.watched==='true');
    assert.equal(requests.findLast(r=>r.route==='history-action').body.watched,true);record('inactive selected episode watched writes shared JSON history');
    await page.getByRole('button',{name:'Mark as unwatched',exact:true}).click();await page.waitForFunction(()=>document.querySelector('[data-episode="7"]')?.dataset.watched==='false');
    await page.getByRole('button',{name:'Prefer this release team',exact:true}).click();await page.waitForTimeout(80);assert.equal(requests.findLast(r=>r.route==='favourite-action').body.teamSlug,'team-one');record('preferred release team uses desktop store');
    assert.equal(await page.locator('#favorite-release').getAttribute('aria-pressed'),'true');
    await page.locator('#favorite-release').click();await page.waitForFunction(()=>document.querySelector('#favorite-release')?.getAttribute('aria-pressed')==='false');
    favouriteDelay=350;await page.locator('#favorite-release').click();await page.evaluate(()=>go('#title/anime-2'));await page.waitForFunction(()=>details?.ref==='anime-2'&&!document.querySelector('#title-content').hidden);await page.waitForTimeout(450);favouriteDelay=0;assert.equal(await page.locator('#favorite-release').getAttribute('aria-pressed'),'false');
    await page.evaluate(()=>go('#title/anime-1'));await page.waitForFunction(()=>details?.ref==='anime-1'&&!document.querySelector('#title-content').hidden);favorite=null;await page.locator('#favorite-release').focus();await page.evaluate(()=>refreshFavourite());assert.equal(await page.locator('#favorite-release').getAttribute('aria-pressed'),'false');assert.equal(await page.evaluate(()=>document.activeElement.id),'favorite-release');record('favorite writes cannot alter another title and desktop refresh preserves focus');

    await page.getByRole('button',{name:'Open on PC',exact:true}).click();await page.waitForTimeout(80);assert.equal(requests.findLast(r=>r.route==='desktop-action').body.action,'title');record('title handoff sends explicit desktop action');
    await page.getByRole('button',{name:'Add to my list',exact:true}).click();await page.locator('dialog select[name="status"]').waitFor();
    await page.locator('dialog select[name="status"]').selectOption('completed');await page.locator('dialog input[name="episodes"]').fill('28');await page.locator('dialog select[name="score"]').selectOption('9.5');await page.locator('dialog textarea[name="note"]').fill('Excellent ending.');await page.locator('dialog button[type="submit"]').click();
    await page.locator('dialog').waitFor({state:'detached'});const listWrite=requests.findLast(r=>r.route==='account-action'&&r.body.action==='list.put');assert.deepEqual(listWrite.body.payload,{status:'completed',episodes:28,score:9.5,note:'Excellent ending.'});record('account list editor sends verified field names and numeric values');
    await page.getByRole('button',{name:'Add to my list',exact:true}).click();await page.locator('dialog select[name="status"]').waitFor();await page.locator('dialog select[name="status"]').selectOption('paused');await page.locator('dialog .editor-advanced summary').click();await page.locator('dialog input[name="startedAt"]').fill('2026-11-01');await page.locator('dialog input[name="finishedAt"]').fill('2026-12-01');await page.locator('dialog input[name="rewatches"]').fill('2');await page.locator('dialog button[type="submit"]').click();await page.locator('dialog').waitFor({state:'detached'});
    const dated=requests.findLast(r=>r.route==='account-action'&&r.body.action==='list.put').body.payload;assert.equal(dated.status,'paused');assert.equal(dated.startedAt,'2026-11-01');assert.equal(dated.finishedAt,'2026-12-01');assert.equal(dated.rewatches,2);record('documented hold status, dates and rewatches');
    accountEntryStatus=403;const beforeDenied=requests.filter(r=>r.route==='account-action').length;await page.getByRole('button',{name:'Add to my list',exact:true}).click();await page.locator('dialog').getByText('This account section is unavailable. Check the account permissions on your PC.',{exact:true}).waitFor();assert.equal(await page.locator('dialog button[type="submit"]').count(),0);assert.equal(requests.filter(r=>r.route==='account-action').length,beforeDenied);await page.locator('dialog').getByRole('button',{name:'Close',exact:true}).click();
    accountEntryStatus=404;await page.getByRole('button',{name:'Add to my list',exact:true}).click();await page.locator('dialog select[name="status"]').waitFor();assert.equal(await page.locator('dialog select[name="status"]').inputValue(),'planned');assert.equal(await page.locator('dialog input[name="episodes"]').inputValue(),'0');await page.locator('dialog').getByRole('button',{name:'Close',exact:true}).click();accountEntryStatus=200;record('account editor distinguishes a missing entry from a denied read without overwriting defaults');
    await navigate('#library?tab=history');await page.locator('.history-card').first().waitFor();assert.equal(await page.locator('.history-card').count(),2);record('library includes history older than recent-title window');
    await navigate('#library?tab=links');await page.locator('.link-history-row').waitFor();await page.getByRole('button',{name:'Open on PC',exact:true}).click();await page.waitForTimeout(80);assert.equal(requests.findLast(r=>r.route==='desktop-action').body.action,'media');record('desktop URL history and handoff');
    await navigate('#library?tab=desktop');await page.locator('#remote-play').waitFor();await page.locator('#remote-play').click();await page.waitForTimeout(120);assert.equal(requests.findLast(r=>r.route==='desktop-action').body.command,'pause');
    await page.locator('#remote-position').evaluate(node=>{node.value='712';node.dispatchEvent(new Event('change',{bubbles:true}));});await page.waitForTimeout(120);const seek=requests.findLast(r=>r.route==='desktop-action'&&r.body.command==='seek');assert.equal(seek.body.sourceToken,'fixture-native-1');assert.equal(seek.body.value,712);record('desktop transport binds command to active source token');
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
    await navigate('#entity/anime/anime-1?section=comments');await page.locator('.comment-card').first().waitFor();await page.locator('.comment-replies summary').click();await page.getByText('Agreed.',{exact:true}).waitFor();record('discussion and lazy replies');
    await navigate('#library?tab=collections');await page.getByRole('button',{name:'New collection',exact:true}).waitFor();await page.getByRole('button',{name:'New collection',exact:true}).click();await page.locator('dialog input[name="name"]').fill('Quiet favorites');await page.locator('dialog button[type="submit"]').click();await page.locator('dialog').waitFor({state:'detached'});assert.equal(requests.findLast(r=>r.route==='account-action'&&r.body.action==='collection.create').body.payload.name,'Quiet favorites');record('collection creation payload');
    await navigate('#library?tab=collection&id=41');await page.getByRole('button',{name:'Reorder titles',exact:true}).waitFor();await page.getByRole('button',{name:'Reorder titles',exact:true}).click();await page.locator('dialog .link-history-row').first().waitFor();await page.locator('dialog .link-history-row').first().locator('[data-direction="moveDown"]').click();await page.locator('dialog').getByRole('button',{name:'Save',exact:true}).click();await page.locator('dialog').waitFor({state:'detached'});const reordered=requests.findLast(r=>r.route==='account-action'&&r.body.action==='collection.reorder');assert.equal(reordered.body.id,'41');assert.deepEqual(reordered.body.payload,{animeIds:[1002,1001]});record('collection order sends all numeric anime IDs and the numeric collection ID');
    await navigate('#library?tab=subscriptions');await page.locator('.history-card').first().waitFor();assert.equal(await page.locator('.history-card a[href="#title/1001"]').count(),1);await page.getByRole('button',{name:'Edit',exact:true}).click();await page.locator('dialog select[name="kind"]').waitFor();assert.equal(await page.locator('dialog select[name="kind"]').inputValue(),'sub');assert.equal(await page.locator('dialog input[name="teams"]').inputValue(),'t_108');await page.locator('dialog select[name="kind"]').selectOption('voice');await page.locator('dialog button[type="submit"]').click();await page.locator('dialog').waitFor({state:'detached'});assert.deepEqual(requests.findLast(r=>r.route==='account-action'&&r.body.action==='subscription.put').body.payload,{kind:'voice',allTeams:false,teams:['t_108']});record('nested subscription response preserves kind and team choices');
    await navigate('#library?tab=saved-collections');await page.getByText('Collection unavailable',{exact:true}).waitFor();assert.equal(await page.locator('.collection-card a[href*="12"]').count(),0);assert.equal(await page.locator('.collection-card a[href*="41"]').count(),1);record('unavailable saved collection is visible without a broken link');
    await navigate('#library?tab=notifications');await page.getByRole('button',{name:'Mark all as read',exact:true}).waitFor();await page.getByRole('button',{name:'Mark all as read',exact:true}).click();await page.waitForTimeout(100);assert.deepEqual(requests.findLast(r=>r.route==='account-action'&&r.body.action==='notifications.read').body.payload,{all:true});assert((await page.locator('.notification-list').innerText()).includes('Your library is ready.'));assert((await page.locator('.notification-list').innerText()).toLowerCase().includes('episodes: 8'));assert.equal(await page.locator('.notification-card a[href="#entity/collection/41?section=comments"]').count(),1);record('notification typed content and mark-read payload');
    await navigate('#library?tab=preferences');await page.locator('select[name="theme"]').waitFor();await page.locator('select[name="theme"]').selectOption('light');assert.equal(await page.locator('html').getAttribute('data-theme'),'light');await page.reload();await page.locator('select[name="theme"]').waitFor();assert.equal(await page.locator('html').getAttribute('data-theme'),'light');record('theme preference survives reload');
    await page.locator('select[name="theme"]').selectOption('dark');
    await navigate('#title/anime-1');await page.locator('#title-content:not([hidden])').waitFor();await page.evaluate(()=>{playing={ref:'anime-1',title:'Fixture video',episode:'7',episodes:[]};placeSession();updateTransport();screen.hidden=false;el("now-playing").textContent=playbackLabel();window.fixtureVideo=video;});
    await page.locator('#player-more > summary').click();await page.keyboard.press('Escape');assert.equal(await page.locator('#player-more').getAttribute('open'),null);assert.equal(await page.evaluate(()=>document.activeElement===document.querySelector('#player-more > summary')),true);
    await page.locator('#player-more > summary').click();await page.locator('#now-playing').click();assert.equal(await page.locator('#player-more').getAttribute('open'),null);record('player options dismiss with Escape and outside click');
    for(const width of [390,694,1024,1366]){await page.setViewportSize({width,height:1024});await page.locator('#player-minimize').click();assert.equal(await page.locator('#watch-dock').getAttribute('data-player-size'),'compact');assert.equal(await page.evaluate(()=>document.querySelector('#video')===window.fixtureVideo),true);const r=await page.locator('#watch-dock').boundingBox();assert(r.x>=0&&r.x+r.width<=width+1);await page.locator('#player-minimize').click();assert.equal(await page.locator('#watch-dock').getAttribute('data-player-size'),'full');}
    record('compact player event integration preserves the same video at four screen widths');
    await page.evaluate(()=>{const descriptor=Object.getOwnPropertyDescriptor(document,'pictureInPictureEnabled'),webkit=video.webkitSupportsPresentationMode;let ready=false;Object.defineProperty(document,'pictureInPictureEnabled',{configurable:true,value:false});video.webkitSupportsPresentationMode=()=>ready;try{updatePresentationControls();if(!el('pip').hidden)throw new Error('Unsupported PiP shown');ready=true;video.dispatchEvent(new Event('loadedmetadata'));if(el('pip').hidden)throw new Error('PiP support was not refreshed for new source');}finally{if(descriptor)Object.defineProperty(document,'pictureInPictureEnabled',descriptor);else delete document.pictureInPictureEnabled;if(webkit)video.webkitSupportsPresentationMode=webkit;else delete video.webkitSupportsPresentationMode;updatePresentationControls();}});record('media-specific WebKit presentation capability refreshes after metadata');
    await page.evaluate(async()=>{let release;const importing=importSubtitles({name:'old-source.vtt',size:100,text:()=>new Promise(resolve=>{release=resolve;})});clearExternalSubtitles();release('WEBVTT\n\n00:00.000 --> 00:05.000\nOld source');await importing;if(externalSubtitleCues.length||externalSubtitleName)throw new Error('Stale subtitle import crossed source boundary');});record('delayed subtitle import cannot cross a cleared source boundary');
    await page.evaluate(async()=>{const descriptor=Object.getOwnPropertyDescriptor(navigator,'wakeLock');let finish,count=0,releases=0,paused=false;Object.defineProperty(video,'paused',{configurable:true,get:()=>paused});Object.defineProperty(navigator,'wakeLock',{configurable:true,value:{request:()=>{count++;return new Promise(resolve=>{finish=resolve;});}}});try{const pending=holdScreenAwake();await holdScreenAwake();if(count!==1)throw new Error('Duplicate wake request');paused=true;releaseScreenWakeLock();finish({release:async()=>{releases++;},addEventListener(){}});await pending;if(releases!==1||screenWakeLock)throw new Error('Stale screen wake lock survived pause');}finally{delete video.paused;if(descriptor)Object.defineProperty(navigator,'wakeLock',descriptor);else delete navigator.wakeLock;}});record('pending screen-wake request is unique and released after pause');

    await page.locator('#stop').click();await page.locator('#watch-dock').waitFor({state:'hidden'});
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
    await page.setViewportSize({width:390,height:844});await navigate('#title/anime-1');await page.locator('#title-content:not([hidden])').waitFor();await page.locator('#language').click();await page.waitForTimeout(60);assert.equal(await page.locator('html').getAttribute('lang'),'uk');await page.screenshot({path:path.join(output,'phone-uk-title.png'),fullPage:true});
    await page.getByRole('button',{name:'До мого списку',exact:true}).click();await page.locator('dialog select[name="status"]').waitFor();const dialogGeometry=await page.locator('dialog').evaluate(node=>({width:node.getBoundingClientRect().width,height:node.getBoundingClientRect().height,scroll:node.scrollHeight,window:innerHeight}));assert(dialogGeometry.width<=390);assert(dialogGeometry.height<=844);await page.keyboard.press('Escape');await page.locator('dialog').waitFor({state:'detached'});record('Ukrainian phone dialog fits viewport and closes by keyboard');
    assert.deepEqual(errors,[]);record('no browser errors or unexpected fixture routes');
  }catch(error){await page.screenshot({path:path.join(output,'failure.png'),fullPage:true}).catch(()=>{});fs.writeFileSync(path.join(output,'failure.txt'),error.stack);throw error;}
  finally{fs.writeFileSync(path.join(output,'result.json'),JSON.stringify({type:'synthetic-ui-contracts',results,errors,requests},null,2));await browser.close();await new Promise(resolve=>server.close(resolve));}
}
run().catch(error=>{console.error(error.stack);process.exitCode=1;server.close();});
