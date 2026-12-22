#include <iostream>
#include <netdb.h>
#include <cstring>
#include <arpa/inet.h>
#include <unistd.h>
#include <vector>
#include <sys/poll.h>
#include <csignal>
#include <cerrno> //* errno belongs to the c library. Don't create your own.
#include <algorithm>
using namespace std;

const size_t MAXDATASIZE = 128;

volatile sig_atomic_t running = 1;

// sigint handler for graceful shutdown
void handle_sigint(int sig) {
    running = 0;
}

void add_to_pfds(vector<pollfd>& pfds, int fd) {
    pollfd pfd;
    pfd.fd = fd;
    pfd.events = POLLIN | POLLHUP;
    pfds.push_back(pfd); 
}

void remove_from_pfds(vector<pollfd>& pfds, int i) {
    close(pfds.at(i).fd);
    swap(pfds.at(i), pfds.at(pfds.size() - 1));
    pfds.pop_back();
}

void cleanup(vector<pollfd>& pfds) {
    for (pollfd pfd : pfds) close(pfd.fd);
    pfds.clear();
}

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

/**
 * Pop and print all complete messages from the outbuf if any exists
 * 
 * @param outbuf the output buffer to print from
 * @returns true if a message was printed.
 */
bool request_print(string& outbuf) {
    size_t i = outbuf.find('\n');
    if (i == string::npos) return false;

    for (i; i != string::npos; i = outbuf.find('\n')) {
        cout << ">> " << outbuf.substr(0, i) << endl;
        outbuf.erase(0, i + 1);
    }
    return true;
}

/**
 * Handles all connections and routes to appropriate helper functions.
 * There will only ever be two connections, so each are handled individually.
 * 
 * @param pfds array of pollfds
 * @param outbuf output parameter of output buffer to be appended
 * 
 * @return whether all operations were successful
 */
bool handle_connections(vector<pollfd>& pfds, string& outbuf) {
    bool success = true;

    pollfd stdin_pfd = pfds.at(0);
    pollfd server_pfd = pfds.at(1);

    // input
    if (stdin_pfd.revents & POLLIN) {
        string buf;
        if (!getline(cin, buf)) {
            cout << "Input closed; shutting down gracefully..." << endl;
            cleanup(pfds);
            exit(1);
        }

        buf += "\n";

        if (buf.size() > MAXDATASIZE) {
            cerr << "Input cannot exceed " << MAXDATASIZE << " bytes" << endl;
            success = false;
        } 
        else if (send(server_pfd.fd, buf.data(), buf.size(), 0) == -1) {
            cerr << "Message failed to send: " << strerror(errno) << endl;
            success = false;
        }
    }

    // server
    if (server_pfd.revents & POLLHUP) {
        remove_from_pfds(pfds, 1);
        cout << "Server disconnected" << endl;
        exit(0);
    }
    else if (server_pfd.revents & POLLIN) {
        string buf(MAXDATASIZE, '\0');
        int bytes = recv(server_pfd.fd, buf.data(), buf.size(), 0);
        if (bytes == -1) {
            cerr << "recv error: " << strerror(errno) << endl;
            success = false;
        }
        else if (bytes == 0) {
            cout << "Server disconnected. Shutting down gracefully..." << endl;
            cleanup(pfds);
            exit(0);
        }
        else {
            buf.resize(bytes);

            //* Sanitize input (look for esc characters)
            replace_if(buf.begin(), buf.end(), [](unsigned char c) {
                return !(isprint(c) || c == '\n');
            }, '?'); // [](){} defines a lambda function

            outbuf += buf;
            request_print(outbuf);
        }
    }

    return success;
}


int main(int argc, char* argv[]) {
    // register sigint
    struct sigaction sa{};
    sa.sa_handler = handle_sigint;
    sigemptyset(&sa.sa_mask);
    sa.sa_flags = 0;

    sigaction(SIGINT, &sa, nullptr);

    // struct addrinfo stores data about addresses to be used in future functions
    struct addrinfo hints, *res;

    vector<pollfd> pfds(0);
    string outbuf = "";

    add_to_pfds(pfds, STDIN_FILENO); // stdin fd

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
        int fd;

        if ((fd = socket(cur->ai_family, cur->ai_socktype, cur->ai_protocol)) == -1) {
            cerr << "socket error: " << strerror(errno) << endl;
            continue;
        }

        cout << "Attempting connection to " << get_ip_str(cur->ai_addr) << endl;

        if (connect(fd, cur->ai_addr, cur->ai_addrlen) == -1) {
            cerr << "connection error: " << strerror(errno) << endl;
            close(fd);
            continue;
        }

        add_to_pfds(pfds, fd);
        
        break;
    }

    freeaddrinfo(res);
    
    if (cur == nullptr) {
        cerr << "client: failed to connect" << endl;
        return 2;
    }

    cout << "Connected successfully to " << get_ip_str(cur->ai_addr) << endl;
    

    while(running) {
        int poll_count = poll(pfds.data(), pfds.size(), 2500);
        if (poll_count < 0) {
            cerr << "poll error";
            continue;
        }
       else if (poll_count > 0) handle_connections(pfds, outbuf);
    }
    
    cout << "Shutting down gracefully..." << endl;

    cleanup(pfds);

    return 0;
}