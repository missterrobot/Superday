import { createServer } from 'node:http'
import { createHmac } from 'node:crypto'
import { pathToFileURL } from 'node:url'
import { home, privacy } from './pages.mjs'

const endpoint = 'https://oauth2.googleapis.com/token'
const userInfo = 'https://openidconnect.googleapis.com/v1/userinfo'
const driveScope = 'https://www.googleapis.com/auth/drive.appdata'
const maxBytes = 8192
const maxResponse = 32768

// Only the desktop client's two grants are accepted. The caller cannot supply
// a network destination, scope, client secret, extra field or repeated field.
export function validate(body, clientId) {
  const form = new URLSearchParams(body)
  if (!clientId || form.get('client_id') !== clientId) return
  const grant = form.get('grant_type')
  const allowed = ['client_id', 'grant_type']
  if (grant === 'authorization_code') {
    allowed.push('code', 'redirect_uri', 'code_verifier')
    const redirect = /^http:\/\/127\.0\.0\.1:([1-9]\d{3,4})\/$/.exec(form.get('redirect_uri') || '')
    if (!redirect || +redirect[1] < 1024 || +redirect[1] > 65535) return
    if (!/^[A-Za-z0-9._~-]{43,128}$/.test(form.get('code_verifier') || '')) return
  } else if (grant === 'refresh_token') {
    allowed.push('refresh_token')
  } else return
  if (form.size !== allowed.length) return
  for (const name of allowed) {
    if (!/^[\x21-\x7E]{1,4096}$/.test(form.get(name) || '')) return
  }
  return form
}

export function makeServer({ clientId, secret, syncRoot, send = fetch, clock = Date.now, maxRequests = 60 }) {
  if (!clientId || !secret) throw new Error('OAuth configuration missing')
  if (syncRoot !== undefined && !/^[0-9a-f]{64}$/.test(syncRoot)) throw new Error('Invalid sync configuration')
  let reset = 0, remaining = 0, pending = 0
  const server = createServer({ maxHeaderSize: 8192, requestTimeout: 10000 }, async (req, res) => {
    const reply = (code, value) => {
      res.writeHead(code, { 'Content-Type': 'application/json', 'Cache-Control': 'no-store',
        'X-Content-Type-Options': 'nosniff', 'Referrer-Policy': 'no-referrer' })
      res.end(JSON.stringify(value))
    }
    if (req.method === 'GET' && (req.url === '/' || req.url === '/privacy')) {
      res.writeHead(200, { 'Content-Type':'text/html; charset=utf-8', 'Cache-Control':'public, max-age=300',
        'Referrer-Policy':'no-referrer', 'X-Content-Type-Options':'nosniff',
        'Content-Security-Policy': "default-src 'none'; style-src 'unsafe-inline'; frame-ancestors 'none'; base-uri 'none'" })
      return res.end(req.url === '/' ? home : privacy)
    }
    if (req.method === 'GET' && req.url === '/health') return reply(200, { ok: true })
    const accountLogin = req.url === '/account-token'
    if (req.method !== 'POST' || (!accountLogin && req.url !== '/token')) return reply(404, {error:'not_found'})
    if (accountLogin && !syncRoot) return reply(503, {error:'temporarily_unavailable'})
    if (req.headers.origin || req.headers.authorization || req.headers.cookie ||
        req.headers['content-type']?.split(';')[0] !== 'application/x-www-form-urlencoded')
      return reply(400, {error:'invalid_request'})
    const length = Number(req.headers['content-length'])
    if (!Number.isInteger(length) || length <= 0 || length > maxBytes)
      return reply(413, {error:'invalid_request'})
    if (clock() >= reset) { reset = clock() + 60000; remaining = maxRequests }
    if (remaining <= 0 || pending >= 4) return reply(429, { error:'temporarily_unavailable' })
    ++pending
    try {
      let input = ''
      for await (const chunk of req) {
        input += chunk.toString('latin1')
        if (input.length > maxBytes) return reply(413, {error:'invalid_request'})
      }
      const form = validate(input, clientId)
      if (!form || (accountLogin && form.get('grant_type') !== 'authorization_code'))
        return reply(400, {error:'invalid_request'})
      --remaining
      form.set('client_secret', secret)
      const signal = AbortSignal.timeout(10500)
      const response = await send(endpoint, {
        method:'POST', body:form, redirect:'error', signal
      })
      const raw = await response.text()
      if (raw.length > maxResponse) throw new Error()
      const result = JSON.parse(raw)
      if (!response.ok) {
        const error = ['invalid_client','invalid_grant','invalid_request'].includes(result.error)
          ? result.error : 'temporarily_unavailable'
        return reply(error === 'temporarily_unavailable' ? 503 : 400, { error })
      }
      if (!result.access_token || result.token_type !== 'Bearer') throw new Error()
      const {access_token, refresh_token, token_type, expires_in, scope} = result
      const output = {access_token, refresh_token, token_type, expires_in, scope}
      if (accountLogin) {
        if (typeof scope !== 'string' || !scope.split(' ').includes(driveScope))
          return reply(403, {error:'drive_required'})
        // Only trust an access token returned directly by Google for this
        // client's code + PKCE grant. No caller-supplied identifier or token.
        const identity = await send(userInfo, {
          headers:{Authorization:'Bearer ' + access_token}, redirect:'error', signal
        })
        if (!identity.ok) throw new Error()
        const profile = await identity.text()
        if (profile.length > maxResponse) throw new Error()
        const {sub, email_verified} = JSON.parse(profile)
        if (email_verified !== true || typeof sub !== 'string' || !/^[\x21-\x7E]{1,255}$/.test(sub))
          return reply(403, {error:'identity_required'})
        output.sync_subject = sub
        output.sync_key = createHmac('sha256', Buffer.from(syncRoot,'hex'))
          .update('superday/sync/v1\0').update(clientId).update('\0').update(sub).digest('hex')
      }
      reply(200, output)
    } catch {
      if (!res.headersSent) reply(502, {error:'temporarily_unavailable'})
    } finally { --pending }
  })
  server.headersTimeout = 8000
  server.setTimeout(12000, socket => socket.destroy())
  return server
}

if (process.argv[1] && import.meta.url === pathToFileURL(process.argv[1]).href) {
  makeServer({clientId:process.env.CLIENT_ID, secret:process.env.CLIENT_SECRET, syncRoot:process.env.SYNC_ROOT_V1})
    .listen(Number(process.env.PORT || 8080), '0.0.0.0')
}
