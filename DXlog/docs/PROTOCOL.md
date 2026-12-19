# IonoTTY → DXLog window protocol

- **Transport:** UDP unicast to `127.0.0.1`, default port **52060** (do not use 12060, which N1MM/DXLog UDP broadcasts use). IonoTTY only sends and expects no reply.
- **Encoding:** UTF-8 (ASCII in practice).
- **Messages:** one message per line, `COMMAND|data`, terminated by `\n`. One datagram may carry several messages (max. 1400 bytes). A line break inside decoded text is encoded as the two characters `\` `n`.

| Command | When | Example |
|---|---|---|
| `HELLO|<name version>` | at start | `HELLO|IonoTTY 1.2` |
| `TXT|<text>` | decoded text | `TXT|CQ TEST OK2ZAW OK2ZAW\n` |
| `TX|<text>` | text IonoTTY transmits (DXLog windows 1.5.0+ show it in another colour, older ones ignore it) | `TX|\nDL1ABC 599 001\n` |
| `CALL|<callsign>` | optional, put a call directly into the log | `CALL|DL1ABC` |
| `CLR|` | clear the window | `CLR|` |

**Sending:** buffer the characters and send after each space or line end, and at the latest 150 ms after the first buffered character (driven by a separate timer). Do not trim spaces. Socket errors are ignored (fire and forget).

# GRITTY interface (used by the GRITTY window)
GRITTY is a TCP server (default port 7500) that sends JSON lines. After a line containing `mtSystemInfo`, the client sends
`{"Command":"cmdRequestMessageTypes","Arguments":["mtCorrChar"]}` + CRLF.
Each `mtCorrChar` message contains `Ch`, `NewLine`, `Weak`, `WordKind` (`ctCall`, `ctExchange`, `ctDe`, `ctCQ`…) and `DeleteCount` (the number of previously shown characters to delete before appending). Source: the GrittyClient demo on [dxatlas.com/gritty](https://www.dxatlas.com/gritty/).
