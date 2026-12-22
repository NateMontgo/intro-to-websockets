#pragma once // stops header from being imported twice in one file
#include <netdb.h>
#include <cstddef>
#include <string>
#include <string_view>

/**
 * Contains data to be paired alongside a pfds array.
 */
class Connection {
    public:
        // max 
        static constexpr std::size_t MAX_DATA_SIZE = 128;
        static constexpr std::size_t MAX_LINE = 256;
        static constexpr std::size_t MAX_OUT = 64 * 1024;

        Connection(int fd, sockaddr_storage addr) : fd_(fd), addr_(addr) {}

        /** @returns the connection's file descriptor. */
        int fd() const;

        /** @returns a formatted ip address string. */
        std::string ip_str() const;

        /**
         * Append raw bytes to the input buffer. Assumes that existing buffer is clean.
         * @param str message to be enqueued.
         * @returns true if message can be enqueued. If false, disconnect the client.
         */
        bool append_in(const std::string_view str);

        /** 
         * @param msg output string containing next message
         * @returns whether message is available 
         * */
        bool next_message(std::string& msg);

        /**
         * enqueue a complete message to the output buffer.
         * @returns false if buffer is full and client should be disconnected.
         */
        bool enqueue_out(const std::string_view str);

        /**
         * Dequeues bytes from front of queue
         * @param bytes number of bytes to dequeue
         * @returns whether input is valid
         */
        bool dequeue_out(std::size_t bytes);

        /** @returns if client has data ready in output buffer */
        bool can_send() const;

        /** @returns content of data in output buffer */
        std::string_view pending() const;


    private:
        int fd_;
        sockaddr_storage addr_;
        std::string bufout_;
        std::string bufin_;
};