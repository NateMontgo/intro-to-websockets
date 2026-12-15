#include <iostream>
#include <netdb.h>
#include <cstring>
#include <unistd.h>
#include <arpa/inet.h>
#include <vector>
#include <poll.h>
#include <csignal>
#include <cerrno> //* errno belongs to the c library. Don't create your own.
#include <algorithm>
using namespace std;

#define MAXDATASIZE 100

volatile sig_atomic_t running = 1;

// sigint handler for graceful shutdown
void handle_sigint(int sig) {
    running = 0;
}

string get_ip_str(const sockaddr *sa) {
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

void add_to_pfds(vector<pollfd>& pfds, int fd) {
    pollfd pfd{}; //* initialize every struct {} to prevent use of leftover memory
    pfd.fd = fd;
    pfd.events = POLLIN | POLLHUP;
    pfds.push_back(pfd); 
}

void remove_from_pfds(vector<pollfd>& pfds, int i) {
    close(pfds.at(i).fd);
    swap(pfds.at(i), pfds.at(pfds.size() - 1));
    pfds.pop_back();
}

int get_listener_socket() {
    
    int status;
    
    // addrinfo stores data about addresses to be used in future functions
    addrinfo hints, *res;

    // socket descriptor
    int listener;

    // hints allows our getaddrinfo search to be more specific
    memset(&hints, 0, sizeof hints);    // clears all adjacent memory space. Ensures fields like ai_protocol are not filled with garbage 
    hints.ai_family = AF_UNSPEC;        // allow either IPV4 or IPV6
    hints.ai_socktype = SOCK_STREAM;    // stream socket
    hints.ai_flags = AI_PASSIVE;        // fetches hostname instead of hardcoding

    // sets res to addrinfo of host at port 4050. Can pass NULL since AI_PASSIVE is enabled
    status = getaddrinfo("127.0.0.1", "4050", &hints, &res);

    if (status != 0) {
        // gai = "Get Address Information"
        // gai_strerror() converts status number into human readable error
        cerr << "gai error: " << gai_strerror(status) << endl;
        exit(1);
    }

    addrinfo *cur;
    // loops through all addrinfo given from response and creates socket descriptor from first valid entry
    for (cur = res; cur != nullptr; cur = cur->ai_next) {
        if ((listener = socket(cur->ai_family, cur->ai_socktype, cur->ai_protocol)) == -1) {
            cerr << "socket error: " << strerror(errno) << endl;
            continue;
        }

        // configure socket settings
        // this particular setting allows socket to reconnect durring the 60 second cooldown
        int opt = 1;
        setsockopt(listener, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof opt);

        // bind the socket to a port
        if (bind(listener, cur->ai_addr, cur->ai_addrlen) == -1) {
            cerr << "bind error: " << strerror(errno) << endl;
            close(listener);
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
    if (listen(listener, 5) == -1) {
        cerr << "listen error: " << strerror(errno) << endl;
        exit(1);
    }

    return listener;
}

/**
 * add incoming connection from the listener socket to pfds
 * 
 * @return if new connection was successful
 */
bool handle_new_connection(vector<pollfd>& pfds) {
    sockaddr_storage connected_addr;
    socklen_t addrsize = sizeof connected_addr;
    int fd = accept(pfds.at(0).fd, reinterpret_cast<sockaddr*>(&connected_addr), &addrsize);
    
    if (fd == -1) {
        cerr << "error handling new connection: " << strerror(errno) << endl;
        return false;
    }

    cout << "Accepting connection from " << get_ip_str(reinterpret_cast<sockaddr*>(&connected_addr)) << endl;

    add_to_pfds(pfds, fd);
    return true;
}

/**
 * Sends BROADCASTMSG to all non-listener sockets (idx > 0)
 * 
 * @returns if broadcast succeeded for all fds in pfds
 */
bool broadcast(const vector<pollfd>& pfds, string msg, size_t sender) {
    if (msg.size() > MAXDATASIZE) {
        cerr << "Input cannot exceed " << MAXDATASIZE << " bytes";
        return false;
    }
    
    bool success = true;
    for (int i = 1; i < pfds.size(); i++) {
        if (i == sender) continue;

        if (send(pfds.at(i).fd, msg.data(), msg.size(), 0) == -1) {
            cerr << "broadcast error: " << strerror(errno) << endl;
            success = false;
            continue;
        }
    }

    return success;
}

/**
 * Handles all connections and routes to appropriate helper functions
 * 
 * @return whether all operations were successful
 */
bool handle_connections(vector<pollfd>& pfds) {
    bool success = true;

    // new connection
    if (pfds.at(0).revents & POLLIN) {
        success = handle_new_connection(pfds) ? success : false;
    }

    // check existing connections
    for (int i = 1; i < pfds.size(); i++) {
        pollfd pfd = pfds.at(i);
        if (pfd.revents & POLLHUP) {
            remove_from_pfds(pfds, i);
            i--;
        }
        else if (pfd.revents & POLLIN) {
            string buf(MAXDATASIZE, '\0');
            int bytes = recv(pfd.fd, buf.data(), buf.size(), 0);
            if (bytes == -1) {
                cerr << "recv error: " << strerror(errno) << endl;
                success = false;
                continue;
            }
            if (bytes == 0) {
                // connection closed
                remove_from_pfds(pfds, i);
                i--;
                continue;
            }
            if (buf.size() > MAXDATASIZE) {
                cerr << "Input cannot exceed " << MAXDATASIZE << " bytes" << endl;
                success = false;   
                continue;
            }

            buf.resize(bytes);
            //* Sanitize input (look for esc characters)
            replace_if(buf.begin(), buf.end(), [](unsigned char c) {
                return !isprint(c);
            }, '?'); // [](){} defines a lambda function

            broadcast(pfds, buf, i);
        }
    }

    return success;
}

int main() {

    // array of polling file descriptors (replaces single socket/connection infrastructure)
    vector<pollfd> pfds(1);

    pfds.at(0).fd = get_listener_socket();
    pfds.at(0).events = POLLIN;

    // register sigint
    struct sigaction sa{};
    sa.sa_handler = handle_sigint;
    sigemptyset(&sa.sa_mask);
    sa.sa_flags = 0;

    sigaction(SIGINT, &sa, nullptr);

    //* override SIGPIPE (harmful behavior inhereted from Unix file descriptors)
    signal(SIGPIPE, SIG_IGN);

    while (running) {
       int poll_count = poll(pfds.data(), pfds.size(), 5000);

       if (poll_count < 0) {
            cerr << "poll error" << endl;
            continue;
       }
       else if (poll_count > 0) handle_connections(pfds);
    }

    cout << "Shutting down gracefully..." << endl;

    for (pollfd pfd : pfds) close(pfd.fd);
    pfds.clear();

    return 0;
}