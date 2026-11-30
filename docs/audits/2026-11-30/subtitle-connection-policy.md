# OpenSubtitles DNS and connection-pinning follow-up — #340

Original assessment date: 2026-11-30. The initial sections describe the implementation and later verification.

## Implemented file-download path

The follow-up separates the service URL from the endpoint Qt dials. Each hop validates the HTTPS host and port, checks the resolved addresses, and submits a numeric destination with the original host for TLS verification, SNI and HTTP Host. The download uses HTTP/1.1 and resolves each manual redirect against the logical URL. A single deadline covers resolution and redirects. The file route carries no OpenSubtitles API key.

The application evaluates the system proxy policy using the logical URL. It reports a direct-connection requirement when the selected route is proxied. Subtitle search and the API POST continue to use the ordinary transport. Regression tests cover address classification and manual redirect handling with a custom Host header. A controlled Qt 6.12/OpenSSL TLS run on Linux also observed the logical SNI and HTTP Host over a numeric connection, negotiated HTTP/1.1, and refused a certificate name mismatch before sending an HTTP request. A Schannel-specific handshake fixture remains separate.

## Original assessment

Do not treat a DNS preflight or the three-setting “IP URL + Host + peerVerifyName” recipe as a complete fix. The recipe can pin a **direct** TLS connection correctly, but the current Qt HTTP/2, redirect, proxy and application wrapper behavior require a dedicated protected-GET path. A small patch that preserves every existing proxy configuration transparently is not available through the public QNetworkAccessManager API.

Keep #340 partial while the current host/port/hop checks ship. The next coherent implementation should separate the logical origin from the connection address, own redirects explicitly, and specify how remote-DNS proxies are handled. A plain preflight followed by a hostname URL leaves a second-resolution/TOCTOU gap and must not be described as connection pinning.

## Primary source inspected

Qt's official qt/qtbase 6.12 branch was fetched through the GitHub API at commit:

`af9c32d2fa709ca496a93ed658980b497461b7fc`

The immutable source URLs are linked below. The conclusions below concern that source snapshot and the public Qt 6.12 API. They are source analysis, not newly executed TLS/proxy experiments.

### 1. Direct TCP destination, certificate verification and SNI

[QNetworkRequest::setPeerVerifyName](https://doc.qt.io/qt-6/qnetworkrequest.html#setPeerVerifyName) separates the certificate-validation hostname from the TCP connection host.

The source path confirms the whole chain:

- [qhttpthreaddelegate.cpp](https://github.com/qt/qtbase/blob/af9c32d2fa709ca496a93ed658980b497461b7fc/src/network/access/qhttpthreaddelegate.cpp), makeCacheKey and startRequest: the connection is created using the URL host; the peer verification name is passed into that connection and included in its cache key.
- [qhttpnetworkconnectionchannel.cpp](https://github.com/qt/qtbase/blob/af9c32d2fa709ca496a93ed658980b497461b7fc/src/network/access/qhttpnetworkconnectionchannel.cpp), ensureConnection: the peer verification name is assigned before connectToHostEncrypted uses the connection host.
- [qhttpnetworkconnection.cpp](https://github.com/qt/qtbase/blob/af9c32d2fa709ca496a93ed658980b497461b7fc/src/network/access/qhttpnetworkconnection.cpp), startHostInfoLookup: a numeric literal selects IPv4/IPv6 without resolving an origin hostname again.
- [OpenSSL backend](https://github.com/qt/qtbase/blob/af9c32d2fa709ca496a93ed658980b497461b7fc/src/plugins/tls/openssl/qtls_openssl.cpp), TLS initialization around line 1445: SNI is derived from the verification name when supplied, converted to ACE, and sent unless SNI is disabled.
- [Schannel backend](https://github.com/qt/qtbase/blob/af9c32d2fa709ca496a93ed658980b497461b7fc/src/plugins/tls/schannel/qtls_schannel.cpp), targetName around line 1050: the verification name also supplies the SNI target.

Therefore, for a direct route, URL host = already validated numeric IP, original Host header, and peerVerifyName = allowed DNS hostname can preserve TLS identity and pin the origin address. Do not disable certificate checking or call ignoreSslErrors. The connection cache includes the verification name, so different logical hosts on a shared IP do not simply collapse into one cached TLS identity.

### 2. The HTTP/2 trap is concrete

[Qt's HTTP/2 header builder](https://github.com/qt/qtbase/blob/af9c32d2fa709ca496a93ed658980b497461b7fc/src/network/access/qhttp2protocolhandler.cpp) constructs :authority from request.url().authority() and drops the ordinary Host header.

Consequently the three-setting recipe sends the numeric IP as HTTP/2 :authority even though certificate checking and SNI use the intended hostname. CDN routing can fail or select the wrong virtual host.

A narrowly scoped Qt-only implementation can deliberately use HTTP/1.1 for these small protected subtitle GETs: set Http2AllowedAttribute=false and Http2DirectAttribute=false, and ensure ALPN is consistent. The HTTP/1 path preserves an explicitly supplied Host field. This protocol choice should be tested, not silently inherited from the default (HTTP/2 is allowed by default).

### 3. Redirects need two URLs

Qt resolves relative redirects against the request URL, and its redirected request copies the original request's ancillary settings. With an IP URL, a relative Location becomes IP-based; a cross-host redirect can retain the old peer verification name/Host unless the application constructs the next hop itself.

Use ManualRedirectPolicy for each single hop. Read the Location/RedirectionTargetAttribute and resolve it against the **logical HTTPS URL**, validate the allowed host and default port, resolve/check/pin the next address, and construct a fresh request. Keep the five-hop budget across the entire operation. Resolve relative paths, query-only redirects and scheme-relative redirects against the logical origin.

There is also a local wrapper interaction: Mikai's current hasCredentialHeader treats Host as a non-public/custom header. runBlockingRequest then replaces ManualRedirectPolicy with SameOriginRedirectPolicy whenever it sees such a header. Thus an attempted outer manual wrapper can accidentally retain internal automatic redirects. The one-hop primitive must explicitly preserve manual policy or expose a narrowly defined nonredirecting internal operation; merely passing ManualRedirectPolicy today is insufficient.

### 4. Proxy behavior is a policy boundary

[QNetworkProxyQuery](https://doc.qt.io/qt-6/qnetworkproxyquery.html) selects routes using the destination hostname and complete URL. Qt's qnetworkreplyhttpimpl.cpp queries the manager's factory with the current request URL. Rewriting to an IP before that query can change PAC results, bypass rules and per-host proxies.

[QNetworkProxy](https://doc.qt.io/qt-6/qnetworkproxy.html) documents remote DNS lookup through SOCKS5 when HostNameLookupCapability is enabled. HTTP CONNECT also supports proxy-side name lookup. Qt's connection code resolves the proxy rather than the origin for such routes.

A correct design must:

1. Select the route using the logical URL, respecting manager-specific and application proxy configuration.
2. Preserve the selected proxy; never silently switch to NoProxy.
3. If sending a numeric CONNECT/SOCKS destination, preserve end-to-end TLS verification/SNI and test the exact wire target.
4. State that local DNS resolution plus a numeric proxy destination changes remote-DNS semantics. This can expose a hostname to the local resolver and break proxy-only/split-DNS environments.
5. If remote DNS semantics must remain unchanged, treat the configured proxy as a trusted enforcement boundary or refuse that route explicitly. Standard proxy behavior does not expose the proxy's selected destination IP to this QNetworkAccessManager caller before connection.

A configured proxy may itself be on localhost or the LAN. It is a user-selected route, not an untrusted redirected origin, so a blanket “reject a private socket peer” rule would break legitimate proxies and still would not validate the remote origin.

### 5. Cancellation and address policy

[QHostInfo::lookupHost](https://doc.qt.io/qt-6/qhostinfo.html#lookupHost) has an asynchronous context-bound callback and abortHostLookup. Use one deadline covering DNS, connection attempts, TLS and all redirects; poll WorkCancellationScope during quiet periods. Do not call synchronous fromName from the URL predicate.

In the inspected qhostinfo.cpp, abortLookup removes queued work or marks active lookup IDs as aborted. It does not forcibly interrupt the operating system resolver call already running. A destroyed callback context prevents a late callback into dead stack state. Caller cancellation can be bounded; a universal guarantee that all underlying DNS activity has terminated immediately would be inaccurate.

Check all returned address families, not just the first A answer. Reject the private/loopback/link-local/ULA cases named in #340 and normalize IPv4-mapped IPv6 before classification. Include null, multicast/broadcast, scoped and other explicitly disallowed local forms. [QHostAddress::isGlobal](https://doc.qt.io/qt-6/qhostaddress.html#isGlobal) is insufficient: Qt considers RFC1918, ULA and even deprecated IPv6 site-local addresses global.

Retain a bounded fallback among already validated IPv4/IPv6 candidates. Selecting a single first IPv6 address and exhausting the whole request timeout before trying IPv4 would regress the existing dual-stack connection behavior. Never retry via the original unresolved hostname.

Because the logical URL becomes an IP inside Qt, cookie/authentication/cache identity also deserves explicit handling. For this credential-free file GET, an isolated, stateless context is simpler than pretending an IP-keyed cookie jar is the original host's cookie jar.

## Meaningful test plan

The essential security assertion is “the forbidden destination observed zero connections/requests”, rather than only an error result.

| Test | Required observation |
|---|---|
| Allowed DNS hostname mapped to a loopback TLS fixture by a test-only connection seam | Successful request with genuine certificate verification; original hostname appears in both Host and captured TLS SNI. |
| Wrong certificate hostname / untrusted issuing CA | Handshake fails; no HTTP request is accepted. Never ignoreSslErrors. |
| TLS fixture advertises HTTP/2 | Protected request either demonstrates correct :authority or explicitly stays HTTP/1.1 with the original Host. |
| 302 to literal 127.0.0.1 | A second listener receives zero connections. |
| Allowed-host redirect whose resolver returns private/ULA/mapped-private addresses | Address policy rejects before opening the next socket; mixed-family answers are covered. |
| Relative and scheme-relative redirects | They resolve against the logical hostname; each new origin receives fresh Host/peerVerifyName and a new policy/DNS check. |
| DNS changes after validation | The connection seam records use of the validated numeric endpoint, not a second hostname resolution. |
| Delayed DNS, TLS stall, quiet body, hop-limit loop | Cancellation and one total deadline terminate the caller; late DNS completion cannot touch expired captures. |
| Two allowed names sharing one numeric IP | Connection/certificate/cookie identity remains separated. |
| Proxy factory requiring the original hostname | Factory receives the logical URL; no silent direct bypass. |
| HTTP CONNECT / SOCKS fixture | Proxy records the intended numeric destination and authentication behavior; TLS still verifies the logical hostname. |
| Remote-DNS-only proxy | The selected policy is tested explicitly: retained trusted-proxy semantics or a clear fail-closed refusal. |

A TLS fixture must trust a private test CA only in that request's QSslConfiguration, with DNS-only SANs and a mismatch case. QSslServer is sufficient for TLS/HTTP behavior, but a single-certificate server alone does **not** prove SNI was sent. Capture the ClientHello through a bounded TCP relay, or use an existing test dependency that exposes a server-name callback. No global trust-store modification, hosts-file edit, production URL relaxation or live OpenSubtitles request is needed.

The production private-address predicate stays strict. Only the fixture's lower connection seam maps a prevalidated logical test endpoint to loopback; the address-policy tests themselves use the real rejection predicate.

## Realistic next implementation

A coherent scoped change would add a protected HTTPS GET helper, a cancellable resolver/address policy, logical-origin manual redirects and an explicit proxy-route policy; then wire only the OpenSubtitles file GET to it. Keep general API requests and downloads on their existing transport until separately justified.

This is a transport-and-fixture change with cross-platform behavior to validate, not a DNS predicate addition. It needs Linux and the shipping Windows TLS backend, plus proxy route tests, before #340 is marked complete. The present audit should accurately retain the implemented host/port/hop protections and the remaining DNS/connection-pinning limitation.
