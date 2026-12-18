import {test} from 'node:test'
import assert from 'node:assert/strict'
import {makeServer, validate} from './server.mjs'

const clientId = 'fixture.apps.googleusercontent.com'
const login = {client_id:clientId, grant_type:'authorization_code', code:'example-code',
  redirect_uri:'http://127.0.0.1:34567/', code_verifier:'x'.repeat(43)}
const refresh = {client_id:clientId, grant_type:'refresh_token', refresh_token:'example-refresh'}

test('restrict the client, grant, fields and callback', () => {
  assert.ok(validate(new URLSearchParams(login), clientId))
  assert.ok(validate(new URLSearchParams(refresh), clientId))
  for (const bad of [{client_id:'different'},{code_verifier:'short'}, {redirect_uri:'https://example.org/'},
    {grant_type:'client_credentials'},{client_secret:'other'}, {url:'https://example.org'},{code:''},
    {redirect_uri:'http://127.0.0.1:65536/'}])
    assert.equal(validate(new URLSearchParams({...login,...bad}),clientId),undefined)
  assert.equal(validate(new URLSearchParams(login)+'&code=another',clientId),undefined)
})

test('only token exchanges leave the service, no browser or workspace requests', async t => {
  let n=0
  const server = makeServer({clientId,secret:'test-only',maxRequests:2,send:async(url,options)=>{
    assert.equal(url,'https://oauth2.googleapis.com/token')
    assert.equal(options.redirect,'error')
    assert.equal(options.body.get('client_secret'),'test-only')
    ++n
    if(n===2) return Response.json({error:'invalid_grant',error_description:'test-only'},{status:400})
    return Response.json({access_token:'fixture',token_type:'Bearer',refresh_token:'fictional',
      internal:'test-only',id_token:'unused'})
  }})
  await new Promise(resolve=>server.listen(0,'127.0.0.1',resolve))
  t.after(()=>server.close())
  const base='http://127.0.0.1:'+server.address().port
  const home = await (await fetch(base+'/')).text()
  assert.match(home, /google-site-verification/)
  assert.match(home, /href="\/privacy"/)
  const privacy = await (await fetch(base+'/privacy')).text()
  assert.match(privacy, /Privacy notice/)
  assert.doesNotMatch(privacy, /google-site-verification/)
  assert.doesNotMatch(home+privacy, /test-only/)
  const send=(body,headers={},path='/token')=>fetch(base+path,{method:'POST',body:new URLSearchParams(body),headers})
  assert.equal((await send(login,{},'/token?query=1')).status,404)
  assert.equal((await send(login,{origin:'https://example.org'})).status,400)
  assert.equal((await send({...login,code:'x'.repeat(9000)})).status,413)
  assert.equal((await send({resume:'test'})).status,400)
  assert.equal(n,0)
  const res=await send(login)
  assert.equal(res.headers.get('cache-control'),'no-store')
  assert.deepEqual(await res.json(),{access_token:'fixture',token_type:'Bearer',refresh_token:'fictional'})
  assert.deepEqual(await (await send(refresh)).json(),{error:'invalid_grant'})
  assert.equal((await send(login)).status,429)
  assert.equal(n,2)
})

test('only a verified Drive code grant yields the stable key for that Google subject', async t => {
  const syncRoot = 'ab'.repeat(32)
  let sub='account-a', verified=true, scope='openid email https://www.googleapis.com/auth/drive.appdata'
  let lookups=0
  const server = makeServer({clientId,secret:'test-only',syncRoot,send:async(url,options)=>{
    assert.equal(options.redirect,'error')
    if(url==='https://oauth2.googleapis.com/token')
      return Response.json({access_token:'fixture',token_type:'Bearer',refresh_token:'fictional',scope})
    assert.equal(url,'https://openidconnect.googleapis.com/v1/userinfo')
    assert.equal(options.headers.Authorization,'Bearer fixture')
    ++lookups
    return Response.json({sub, email_verified:verified})
  }})
  await new Promise(resolve=>server.listen(0,'127.0.0.1',resolve))
  t.after(()=>server.close())
  const send=(form=login,path='/account-token')=>fetch('http://127.0.0.1:'+server.address().port+path,
      {method:'POST',body:new URLSearchParams(form)})
  for (const form of [refresh,{...login,sub},{...login,access_token:'supplied'}])
    assert.equal((await send(form)).status,400)
  assert.equal((await (await send(login,'/token')).json()).sync_key,undefined)
  assert.equal(lookups,0)
  const result=await send()
  assert.equal(result.headers.get('cache-control'),'no-store')
  const first=await result.json()
  assert.equal(first.sync_subject,sub)
  assert.match(first.sync_key,/^[a-f0-9]{64}$/)
  assert.ok(!JSON.stringify(first).includes(syncRoot))
  assert.equal((await (await send()).json()).sync_key,first.sync_key)
  sub='account-b'
  const other=await (await send()).json()
  assert.equal(other.sync_subject,sub)
  assert.notEqual(other.sync_key,first.sync_key)
  verified=false
  assert.deepEqual(await (await send()).json(),{error:'identity_required'})
  verified=true
  scope='openid email'
  assert.deepEqual(await (await send()).json(),{error:'drive_required'})
  assert.equal(lookups,4)
})
