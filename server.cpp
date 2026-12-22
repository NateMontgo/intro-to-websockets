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
#include <unordered_map>
#include "connection.hpp"
using namespace std;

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

void add_connection(unordered_map<int, Connection>& connections, int fd, sockaddr_storage addr) {
    Connection c(fd, addr);
    connections.insert({fd, c});
}

void remove_connection(unordered_map<int, Connection>& connections, int fd) {
    connections.erase(fd);
    close(fd);
}

/** @returns file descriptor for the listening socket */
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
bool handle_new_connection(unordered_map<int, Connection>& connections, pollfd listener) {
    sockaddr_storage connected_addr;
    socklen_t addrsize = sizeof connected_addr;
    int fd = accept(listener.fd, reinterpret_cast<sockaddr*>(&connected_addr), &addrsize);
    
    if (fd == -1) {
        cerr << "error handling new connection: " << strerror(errno) << endl;
        return false;
    }

    cout << "Accepting connection from " << get_ip_str(reinterpret_cast<sockaddr*>(&connected_addr)) << endl;

    add_connection(connections, fd, connected_addr);
    return true;
}

/**
 * Sends BROADCASTMSG to all non-listener sockets (idx > 0)
 * 
 * @returns if broadcast succeeded for all fds in pfds
 */
bool broadcast(unordered_map<int, Connection>& connections, int fd) {
    bool success = true;
    Connection& sender = connections.at(fd);

    string msg;
    while (sender.next_message(msg)) {
        msg += "\n";
        for (auto& [fd, connection] : connections) {
            if (fd == sender.fd()) continue;
            if (!connection.enqueue_out(msg)) {
                cerr << "Output buffer is full. Disconnecting " << connection.ip_str() << "..." << endl;
                remove_connection(connections, fd);
                success = false;
            }
        }
    }

    return success;
}

/**
 * Handles all connections and routes to appropriate helper functions
 * 
 * @return whether all operations were successful
 */
bool handle_connections(unordered_map<int, Connection>& connections, vector<pollfd> pfds) {
    bool success = true;

    // new connection
    if (pfds.at(0).revents & POLLIN) {
        success = handle_new_connection(connections, pfds.at(0)) ? success : false;
        cout << "Connection success: " << success << endl;
    }

    // check existing connections
    for (int i = 1; i < pfds.size(); i++) {
        pollfd pfd = pfds.at(i);
        Connection& connection = connections.at(pfd.fd);
        if (pfd.revents & POLLHUP)
            remove_connection(connections, pfd.fd);
        else if (pfd.revents & POLLIN) {
            string buf(Connection::MAX_DATA_SIZE, '\0');
            int bytes = recv(pfd.fd, buf.data(), buf.size(), 0);
            if (bytes == -1) {
                cerr << "recv error: " << strerror(errno) << endl;
                success = false;
                continue;
            }
            if (bytes == 0) {
                // connection closed
                remove_connection(connections, pfd.fd);
                continue;
            }
            if (buf.size() > Connection::MAX_DATA_SIZE) {
                cerr << "Input cannot exceed " << Connection::MAX_DATA_SIZE << " bytes" << endl;
                success = false;   
                continue;
            }

            buf.resize(bytes);
            //* Sanitize input (look for esc characters)
            replace_if(buf.begin(), buf.end(), [](unsigned char c) {
                return !(isprint(c) || c == '\n');
            }, '?'); // [](){} defines a lambda function

            if (!connection.append_in(buf)) {
                cerr << "Input buffer full. Disconnecting " << connection.ip_str() << "..." << endl;
                remove_connection(connections, pfd.fd);
                success = false;
                continue;
            }

            broadcast(connections, pfd.fd);
        }
        else if (pfd.revents & POLLOUT) {
            int bytes = send(connection.fd(), connection.pending().data(), connection.pending().size(), 0);
            if (bytes == -1)
                cerr << "Send err: " << strerror(errno) << endl;
            else
                connection.dequeue_out(bytes);
        }
    }

    return success;
}

int main() {
    // hashmap of connection data keyed by fd
    unordered_map<int, Connection> connections{};

    int listener = get_listener_socket();

    // register sigint
    struct sigaction sa{};
    sa.sa_handler = handle_sigint;
    sigemptyset(&sa.sa_mask);
    sa.sa_flags = 0;

    sigaction(SIGINT, &sa, nullptr);

    //* override SIGPIPE (harmful behavior inhereted from Unix file descriptors)
    signal(SIGPIPE, SIG_IGN);

    while (running) {
        // reconstruct from list of connections on every iteration
        vector<pollfd> pfds{
            {listener, POLLIN, 0}
        };
        for (const auto& [fd, connection] : connections) {
            short events = POLLIN;
            if (connection.can_send()) events = events | POLLOUT;
            pollfd pfd{fd, events, 0};
            pfds.push_back(pfd);
        }

       int poll_count = poll(pfds.data(), pfds.size(), 5000);

       if (poll_count < 0) {
            cerr << "poll error" << endl;
            continue;
       }
       else if (poll_count > 0) handle_connections(connections, pfds);
    }

    cout << "Shutting down gracefully..." << endl;

    for (const auto& [fd, connection] : connections)
        close(fd);

    return 0;
}