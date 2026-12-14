# Module `std/http`

[All modules](index.md)

HTTP/1.1 (RFC 9110, RFC 9112) over plain TCP: a client that sends a request and reads
the reply, and a server that answers requests with a function of yours.

```gamma
http :: import "std/http"
net :: import "std/net"

hello :: fn(req: http.Request, res: ^http.Response) needs Alloc {
    if req.path is not "/" {
        res.status = 404;
        return
    }
    res.add_header("Content-Type", "text/html; charset=utf-8");
    res.body.write("<h1>Hello from {}</h1>\n", req.headers.find("Host") or "?");
    return
}

run :: fn() -> IoError!() needs Alloc + Net + Out + Clock {
    l := try Net.listen("127.0.0.1", 8080);
    print("listening on http://127.0.0.1:8080/\n");
    return http.serve(l, hello)
}

main :: fn() {}                                 // `run` is checked, not run
```

And a client:

```gamma
http :: import "std/http"

fetch :: fn() -> http.Error!() needs Alloc + Net + Out {
    reply := try http.get("http://example.com/");
    defer reply.deinit();
    print("{} {}, {} bytes\n", reply.status, reply.reason, reply.body.len);
    return
}

main :: fn() {}                                 // `fetch` is checked, not run
```

The library speaks HTTP/1.1 without TLS: `https` URLs are an error (TLS is cryptography,
which belongs in packages). Each connection carries one request: the client and the
server both send `Connection: close`. The server handles one connection at a time;
accept connections yourself and pass each to `handle_connection` on a thread or fiber of
your own to serve several at once. Request and reply bodies are read whole into memory,
up to a limit. Bodies may be sent with `Content-Length` or chunked; the library sends
`Content-Length`. The server dates each reply with the wall clock (the `Date` field
RFC 9110 requires), so serving needs `Clock`.

## Structs

### `Reply`

```gamma
Reply :: struct {
    pub status: u16,
    pub reason: string,
    pub headers: Headers,
    pub body: []const u8,
    // private fields omitted
}
```

A reply from a server. Release it with `deinit`.

Fields:

- `status`: The status code: 200, 404, …
- `reason`: The reason phrase after the code, such as `OK`; servers may send any text.

### `Header`

```gamma
Header :: struct {
    pub name: string,
    pub value: string,
}
```

A header field: a name (compared without regard to case) and its value.

### `Headers`

```gamma
Headers :: struct {
    pub items: []const Header,
}
```

The header fields of a message, in the order they arrived.

### `Limits`

```gamma
Limits :: struct {
    pub head: usize = 64 * 1024,
    pub body: usize = 16 * 1024 * 1024,
}
```

Size limits for what is read from the peer.

Fields:

- `head`: The request or status line and the header fields together.
- `body`: The body.

### `Request`

```gamma
Request :: struct {
    pub method: string,
    pub target: string,
    pub path: string,
    pub query: ?string,
    pub headers: Headers,
    pub body: []const u8,
}
```

A request, as a handler sees it. Its strings are valid until the handler returns.

Fields:

- `method`: `GET`, `POST`, …, as sent (methods are case-sensitive).
- `target`: The request target as sent: `/path?query` (or `*`, or an absolute URL from a proxy).
- `path`: The target's path, still percent-encoded (decode it with `url.decode`).
- `query`: The target's query, still encoded (split it with `url.query_pairs`).

### `Response`

```gamma
Response :: struct {
    pub status: u16 = 200,
    pub body: List(u8),
    // private fields omitted
}
```

What a handler answers: a status (200 unless changed), header fields and a body. The
server adds `Date`, `Content-Length` and `Connection: close`, and `Content-Type:
text/plain; charset=utf-8` if the body is not empty and no `Content-Type` was added.

Fields:

- `body`: The body; append to it with `res.body.write(…)`, `res.body.extend(…)` or a
  `json.writer(&res.body)`.

## Enums

### `Error`

```gamma
Error :: enum {
    Io(IoError),
    Url(url.ParseError),
    UnsupportedUrl,
    BadMessage(string),
    Unsupported(string),
    TooLarge,
}
```

Why a request or a reply failed.

Variants:

- `Io`: The connection failed or was closed early.
- `Url`: The URL is malformed.
- `UnsupportedUrl`: The URL is not an absolute `http` URL with a host (an `https` URL needs TLS, which
  the library does not have).
- `BadMessage`: The peer sent something that is not HTTP/1.x; the text says what.
- `Unsupported`: The peer used a feature the library does not support (a transfer coding other than
  chunked); the text says which.
- `TooLarge`: The header or the body was larger than the limit.

## Type aliases

### `Handler`

```gamma
Handler :: fn(req: Request, res: ^Response) needs Alloc
```

The handler a server calls for each request: it fills in the response. Its allocations
are the server's: if memory runs out, the client gets `500 Internal Server Error`
instead, and the server goes on.

## Functions

### `deinit`

```gamma
#invalidates(r)
deinit :: fn(r: ^Reply)
```

Releases the reply's memory; its strings are no longer valid.

### `get`

```gamma
get :: fn(target: string, limits: Limits = Limits()) -> Error!Reply needs Alloc + Net
```

Sends a `GET` request for the absolute `http` URL `target` and reads the reply.

### `request`

```gamma
request :: fn(method: string, target: string, headers: []const Header, body: []const u8, limits: Limits = Limits()) -> Error!Reply needs Alloc + Net
```

Sends a request with the `method`, header fields and body given to the absolute `http`
URL `target`, and reads the reply. The library adds `Host`, `Connection: close` and,
when there is a body or the method is `POST` or `PUT`, `Content-Length`; `headers`
must not contain those.

### `send_request`

```gamma
send_request :: fn(s: net.Socket, method: string, u: url.Url, headers: []const Header, body: []const u8) -> Error!() needs Alloc + Net
```

Writes a request to an open connection: the first half of `request`, for connections
you manage yourself. `u` gives the host and the target (its path and query).

### `read_reply`

```gamma
read_reply :: fn(s: net.Socket, method: string, limits: Limits = Limits()) -> Error!Reply needs Alloc + Net
```

Reads the reply to a request sent on `s` with `send_request`: the second half of
`request`. `method` is the request's, since the reply to `HEAD` has no body.

### `find`

```gamma
find :: fn(h: Headers, name: string) -> ?string
```

The value of the first field named `name` (in any case), if there is one.

### `add_header`

```gamma
add_header :: fn(r: ^Response, name, value: string) needs Alloc
```

Adds a header field to the response. The name must be a token and the value must not
contain a line break (a trap otherwise, which prevents a value taken from a request from
injecting fields); the server's own fields (`Date`, `Content-Length`,
`Transfer-Encoding`, `Connection`) may not be added.

### `reason`

```gamma
reason :: fn(status: u16) -> string
```

The reason phrase of a status code (`Not Found` for 404), or the empty string for one
RFC 9110 does not define.

### `write_date`

```gamma
write_date :: fn(t: time.DateTime, out: ^List(u8)) needs Alloc
```

The `Date` field's form of the time `t` (RFC 9110's IMF-fixdate, always in GMT):
`Sun, 06 Nov 1994 08:49:37 GMT`, appended to `out`.

### `handle_connection`

```gamma
handle_connection :: fn(s: net.Socket, handle: Handler, limits: Limits = Limits()) -> Error!() needs Alloc + Net + Clock
```

Reads one request from the connection `s`, answers it with `handle` and closes the
connection. Malformed requests are answered by the server itself (400, 413, 431, 501,
505). The error is returned for your logs; the client has had the best answer possible.

### `serve`

```gamma
serve :: fn(l: net.Listener, handle: Handler, limits: Limits = Limits()) -> IoError!() needs Alloc + Net + Clock
```

Serves requests on `l`, one connection at a time, with `handle`, until accepting a
connection fails (then the error is returned). Errors of single connections do not stop
it.
