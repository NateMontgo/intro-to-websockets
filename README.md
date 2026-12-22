# Intro To Websockets
This repository acts as my low level introduction to websockets. The codebase follows [Beej's Guide to Network Programming](https://beej.us/guide/bgnet/).

## AI Usage
AI was used minimally to aid learning in the following ways:

 - To search for the learning materials used
 - To summarize Google search results
 - To perform security audits on the codebase

Outside of search results and security audits, no code was AI generated. AI was used to aid the learning process, not replace it.

## Security Audit
Claude performed a security audit on 12/14/2026 and 12/21/2026. Changes made as a result are marked with `//*`. I have learned to adapt the following practices as a result of this audit.

 - Disable the `SIGPIPE` signal with `signal(SIGPIPE, SIG_IGN);`. UNIX Sockets were built off of file descriptors. SIGPIPE is useful in file descriptors but is harmful for sockets.
 - Initialize all structs (general c++ practice)
 - Place sockets in non-blocking mode to prevent DOS attacks
 - Sanitize for escape sequences
 - Create a buffer queue for incoming and outgoing data
 - Kick clients that are inactive or have filled their data buffer
 - Be careful when disconnecting clients within a loop. If necessary, mark for removal and remove after the loop
