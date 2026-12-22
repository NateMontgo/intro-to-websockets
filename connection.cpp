#include "connection.hpp"
#include <arpa/inet.h>
#include <iostream>

using namespace std;

int Connection::fd() const {return fd_;}

string Connection::ip_str() const {
    const sockaddr* sa = reinterpret_cast<const sockaddr*>(&addr_);

    if (!sa) return "Empty sa";

    //* use INET6 len to fit all types of addresses
    char buf[INET6_ADDRSTRLEN];    
    const void* cp = nullptr;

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
    if (!inet_ntop(sa->sa_family, cp, buf, sizeof buf))
        return "Failed to resolve ntop";

    return string(buf);
}

bool Connection::append_in(const string_view str) {
    //* Function optimized by Claude Opus 5.5
    size_t last_n = bufin_.rfind('\n');
    size_t line_len = (last_n == string::npos) ? bufin_.size() : bufin_.size() - last_n;

    for (char c : str) {
        if (c == '\n') line_len = 0;
        else if (++line_len > MAX_LINE) return false;
    }

    bufin_ += str;
    return true;
}

bool Connection::next_message(string& msg) {
    size_t end = bufin_.find('\n');
    if (end == std::string::npos)
        return false;
    
    msg = bufin_.substr(0, end);
    bufin_.erase(0, end + 1);
    return true;
}

bool Connection::enqueue_out(const string_view str) {
    if (bufout_.size() + str.size() > MAX_OUT)
        return false;

    bufout_ += str;
    return true;
}

bool Connection::dequeue_out(size_t bytes) {
    if (bytes > bufout_.size()) return false;

    bufout_.erase(0, bytes);
    return true;
}

bool Connection::can_send() const {return !bufout_.empty();}

string_view Connection::pending() const {return bufout_;}