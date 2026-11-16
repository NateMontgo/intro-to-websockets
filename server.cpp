#include <iostream>
#include <netdb.h>
#include <cstring>
#include <unistd.h>
using namespace std;

// global var that stores err numbers
int errno;

int main() {
    int status;

    // struct addrinfo stores data about addresses to be used in future functions
    struct addrinfo hints, *res;

    // socket descriptor
    int s;
    int connected_s;

    // storage of incoming connection
    struct sockaddr_storage connected_addr;

    // hints allows our getaddrinfo search to be more specific
    memset(&hints, 0, sizeof hints);    // clears all adjacent memory space. Ensures fields like ai_protocol are not filled with garbage 
    hints.ai_family = AF_UNSPEC;        // allow either IPV4 or IPV6
    hints.ai_socktype = SOCK_STREAM;    // stream socket
    hints.ai_flags = AI_PASSIVE;        // fetches hostname instead of hardcoding

    // sets res to addrinfo of host at port 4050. Can pass NULL since AI_PASSIVE is enabled
    status = getaddrinfo(NULL, "4050", &hints, &res);

    if (status != 0) {
        // gai = "Get Address Information"
        // gai_strerror() converts status number into human readable error
        cerr << "gai error: " << gai_strerror(status) << endl;
        exit(1);
    }

    struct addrinfo *cur;
    // loops through all addrinfo given from response and creates socket descriptor from first valid entry
    for (cur = res; cur != nullptr; cur = cur->ai_next) {
        if ((s = socket(cur->ai_family, cur->ai_socktype, cur->ai_protocol)) == -1) {
            cerr << "socket error: " << strerror(errno) << endl;
            continue;
        }

        //* note: typically you would configure the socket options here

        // bind the socket to a port
        if (bind(s, cur->ai_addr, cur->ai_addrlen) == -1) {
            cerr << "bind error: " << strerror(errno) << endl;
            continue;
        }

        break;
    }
    
    if (cur == nullptr) {
        cerr << "socket error: socket failed to bind" << endl;
        exit(1);
    }

    // done with this addrinfo
    freeaddrinfo(res);

    // creates connection queue
    if (listen(s, 5) == -1) {
        cerr << "listen error: " << strerror(errno) << endl;
        exit(-1);
    }

    while (1) {
        socklen_t addrsize = sizeof connected_addr;
        // typecast from sockaddr_storage to sockaddr
        connected_s = accept(s, (struct sockaddr *)&connected_addr, &addrsize);

        if (connected_s == -1) {
            cerr << "accept error: " << strerror(errno) << endl;
            continue;
        }

        if (send(connected_s, "Hello World!", 12, 0) == -1) {
            cerr << "send error: " << strerror(errno) << endl;
            continue;
        }

        close(connected_s);
    }

    return 0;
}