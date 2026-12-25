# C HTTP Server

A multithreaded HTTP/1.1 static file server written in C with POSIX sockets and pthreads. It uses no external libraries.

It serves the files in `www/`. Each client gets its own thread, so a slow or idle client doesn't hold up the others.

## Run it

You need `gcc`, `make`, and macOS or Linux.

```bash
git clone https://github.com/shounit-kamboj/c-http-server.git
cd c-http-server
make
./server
```

Then open http://localhost:6969. Start it from the project folder, because it looks for `./www`.

> **Run this on a network you trust.** It's a learning project, and it listens on every network interface, so other devices on the network can open it.

## Features

- **One thread per connection:** the main thread accepts connections and hands each one to a new pthread. Threads are detached, so their memory is freed as soon as the client leaves.
- **Keep-alive:** a client can send several requests over one connection. `TCP_NODELAY` is on, so each response goes out right away.
- **Streaming:** files are sent in 4 KB chunks, so a large file is never loaded into memory in full. If `send()` only accepts part of a chunk, the server sends the rest.
- **404 page:** missing files get a `404 Not Found` response.
- **Stays inside `www/`:** any path containing `..` gets a 404, so a request can't climb out to other files.
- **Survives early disconnects:** `SIGPIPE` is ignored, so a client that leaves mid-response only ends its own connection.

## How it works

1. `main()` opens a TCP socket on port 6969 and waits in `accept()`.
2. Each new connection starts a thread running `handle_client()`.
3. The thread reads a request and splits the first line into method, path and version.
4. `/` maps to `www/index.html`. Any other path maps to the matching file in `www/`, unless it contains `..`.
5. `http_serve_file()` sends the headers, then streams the file.
6. The thread waits for the next request, and exits when the client disconnects or a request fails.

Requests are parsed with a small string view type: a pointer and a length. Splitting a request gives pieces that point into the original buffer, so the text is never copied.

### Why threads

The first version handled one client at a time. Browsers often open a connection and leave it idle, and one idle connection was enough to block every other client.

You can check that this no longer happens. Open an idle connection in one terminal:

```bash
nc localhost 6969
```

Then request a page in another. It should load straight away:

```bash
curl -i http://localhost:6969/
```

## Test results

Built with `gcc -O3` on a 2-core Linux machine, with the client on the same machine.

| Test | Result |
|---|---|
| 1,000 connections open at once, each requesting a page | All 1,000 got a `200`, in 5 out of 5 runs |
| Page request with 200 idle connections open | Served in about 30 ms |
| Repeat requests on one connection | 0.04 ms each (44 ms before `TCP_NODELAY`) |
| 280,000 connections in a row | No failures (it stopped at about 32,700 before threads were detached) |
| 900 clients that disconnect mid-download | Server keeps running |
| Paths such as `/../Makefile` | `404` |
| 10.9 MB image download | Identical to the original file |
| 600 random and malformed requests, with AddressSanitizer | No memory errors |
| The same requests from 8 clients at once, with ThreadSanitizer | No data races |

### Why `TCP_NODELAY`

The server sends the headers and the file separately. By default, TCP holds back a second small piece until the first is confirmed (Nagle's algorithm), and clients can delay that confirmation by about 40 ms. On a reused connection, that added about 44 ms to every request. `TCP_NODELAY` turns the holding back off.

### What threads don't fix

Threads stop clients from blocking each other, but they don't make short requests faster. With 8 clients opening a new connection for every request, this version handled about 20,000 requests per second. The single-threaded one handled about 44,000, because it doesn't start a thread each time. A thread pool would avoid that cost.

## Files

| File | Contents |
|---|---|
| `server.c` | Sockets, threads, request parsing and responses |
| `string_op.h` | String view type and splitter |
| `fs.h` | File size and existence checks |
| `www/` | The files being served |

## Known limitations

- **Content type:** every response is labelled `text/html`, including images.
- **HTTP support:** the method and request headers are ignored, query strings aren't supported, and malformed requests are dropped without a `400` response.
- **Request size:** each request is assumed to arrive in a single read of up to 1,023 bytes.