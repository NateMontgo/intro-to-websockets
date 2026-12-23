# Intro To Websockets
This repository acts as my low level introduction to TCP sockets and websockets. The codebase follows [Beej's Guide to Network Programming](https://beej.us/guide/bgnet/) and [MDN's "Writing WebSocket Servers"](https://developer.mozilla.org/en-US/docs/Web/API/WebSockets_API/Writing_WebSocket_servers).

## AI Usage
AI was used minimally to aid learning in the following ways:

 - To search for the learning materials used
 - To summarize Google search results
 - To perform security audits on the codebase

Outside of search results and security audits, no code was AI generated. AI was used to aid the learning process, not replace it.

## How to run
Compile `connection.cpp` and `server.cpp` together. Then, compile `client.cpp`. Run the server. When running a client, pass the string ip address of the server as an argument, or leave the arguments empty to connect to a server running on the local machine.

## Future Work
The next step is to upgrade from a basic TCP socket connection to a WebSocket connection. The simplified WebSocket implementation will meet the following requirements:

 - As required by RFC 6455, client to server connections require masking
 - The standard client, server response, and closing handshakes are supported
 - Pings and Pongs are supported (opcodes `0x9` and `0xA`)
 - Text and continuation frames are supported (opcodes `0x0` and `0x1`)
 - Transmitting binary data is NOT supported
 - Extensions are NOT supported
 - 64 bit payload lengths are NOT supported, but 16 bit and under payload lengths are

## Security Audit
Claude performed a security audit on 12/14/2026 and 12/21/2026. Changes made as a result are marked with `//*`. I have learned to adapt the following practices as a result of this audit.

 - Disable the `SIGPIPE` signal with `signal(SIGPIPE, SIG_IGN);`. UNIX Sockets were built off of file descriptors. SIGPIPE is useful in file descriptors but is harmful for sockets.
 - Initialize all structs (general c++ practice)
 - Place sockets in non-blocking mode to prevent DOS attacks
 - Sanitize for escape sequences
 - Create a buffer queue for incoming and outgoing data
 - Kick clients that are inactive or have filled their data buffer
 - Be careful when disconnecting clients within a loop. If necessary, mark for removal and remove after the loop
