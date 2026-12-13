#include <iostream>
#include <netdb.h>
#include <cstring>
#include <arpa/inet.h>
#include <unistd.h>
using namespace std;


#define MAXDATASIZE 100

// reads sa and sets s to printable ip address. Returns 0 on success, -1 on fail
// we return a string to bypass the headache of passing a char string by ref and tracking buf size
// return an optional string if output will be used for more than a simple cout
string get_ip_str(const struct sockaddr *sa) {
    if (!sa) return "Empty sa";

    char buf[INET6_ADDRSTRLEN]{};    
    const void* cp = nullptr;
    string* s;

    switch(sa->sa_family) {
        case AF_INET:
            // reinterpret_cast is a safer typecast method
            cp = &reinterpret_cast<const sockaddr_in*>(sa)->sin_addr;
            break;
        case AF_INET6:
            cp = &reinterpret_cast<const sockaddr_in6*>(sa)->sin6_addr;
            break;
        default:
            return "Invalid AF";
    }

    // ntop stands for "network to printable"
    if (!inet_ntop(sa->sa_family, cp, buf, sizeof(buf)))
        return "Failed to resolve ntop";

    return string(buf);
}

int main(int argc, char* argv[]) {
    // struct addrinfo stores data about addresses to be used in future functions
    struct addrinfo hints, *res;

    // stores socket descriptor
    int s;

    // stores num of bytes received
    int numbytes;

    // hints allows our getaddrinfo search to be more specific
    memset(&hints, 0, sizeof hints);    // clears all adjacent memory space. Ensures fields like ai_protocol are not filled with garbage 
    hints.ai_family = AF_UNSPEC;        // allow either IPV4 or IPV6
    hints.ai_socktype = SOCK_STREAM;    // stream socket

    if (int status = getaddrinfo(argv[1], "4050", &hints, &res); status != 0) {
        cerr << "gai error: " << gai_strerror(status);
        exit(1);
    }

    addrinfo* cur;
    for (cur = res; cur != nullptr; cur = cur->ai_next) {
        if ((s = socket(cur->ai_family, cur->ai_socktype, cur->ai_protocol)) == 1) {
            cerr << "socket error: " << strerror(errno) << endl;
            continue;
        }

        cout << "Attempting connection to " << get_ip_str(cur->ai_addr) << endl;

        if (connect(s, cur->ai_addr, cur->ai_addrlen) == -1) {
            cerr << "connection error: " << strerror(errno) << endl;
            close(s);
            continue;
        }

        break;

    }
    
    if (cur == nullptr) {
        cerr << "client: failed to connect" << endl;
        return 2;
    }

    cout << "Connected successfully to " << get_ip_str(cur->ai_addr) << endl;
    
    string buf(MAXDATASIZE, '\0');

    while(1) {
        if ((numbytes = recv(s, buf.data(), buf.size(), 0)) == -1) {
            cerr << "recv error: " << strerror(errno) << endl;
            return 1;
        }

        // temp solution. In practice, use polling (see next commit);
        if (buf.at(0) != 'H') break;

        cout << ">> " << buf << endl;
    }

    return 0;
}