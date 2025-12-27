#include "util.h"
#include <cerrno>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <iostream>
#include <linux/netlink.h>
#include <string>
#include <sys/socket.h>
#include <vector>

namespace utils::rtnetlink {

    class RequestFailed : public std::exception {
    private:
        std::string reason_;

    public:
        RequestFailed(std::string reason) : reason_(reason) {};
        
        const char *what() const noexcept override {
            return reason_.c_str();
        }
    };

    class ReceiveFailed : public std::exception {
    private:
        std::string reason_;

    public:
        ReceiveFailed(std::string reason) : reason_(reason) {};
        
        const char *what() const noexcept override {
            return reason_.c_str();
        }
    };

    void request(int controlSocket, nlmsghdr *request) {
        // Typed to match nlmsg_seq
        static uint32_t sequence_number{};
        sequence_number++;
        
        // Set sequence number
        request->nlmsg_seq = sequence_number;
        // Mark this as a request requiring ACK
        request->nlmsg_flags |= (NLM_F_REQUEST | NLM_F_ACK);
        
        // We want to send the request to the kernel
        sockaddr_nl destination{};
        destination.nl_family = AF_NETLINK;
        destination.nl_pid = 0;

        // We want to send what is in request
        iovec payload{};
        payload.iov_base = request;
        payload.iov_len = request->nlmsg_len;

        // Assemble these together
        msghdr message{};
        message.msg_name = &destination;
        message.msg_namelen = sizeof(destination);
        message.msg_iov = &payload;
        message.msg_iovlen = 1;

        // Send the message!
        if (sendmsg(controlSocket, &message, 0) < 0) {
            throw RequestFailed("Could not send request with errno: " + std::to_string(errno));
        }

        // Presize receive buffer
        std::vector<std::byte> buffer;
        buffer.reserve(4096); 

        // Look for acknowledgement
        for(;;) {
            try {
                receive_datagram(controlSocket, buffer);
            } catch (const ReceiveFailed &err) {
                std::cout << err.what() << "\n";
                continue;
            }
            
            int length = static_cast<int>(buffer.size());
            // The vector of bytes in buffer.data() is a contiguous sequence of nlmsghdr
            nlmsghdr* netlinkMessage = reinterpret_cast<nlmsghdr*>(buffer.data());

            for (; NLMSG_OK(netlinkMessage, length); netlinkMessage = NLMSG_NEXT(netlinkMessage, length)) {
                // Not our sequence number
                if (netlinkMessage->nlmsg_seq != sequence_number) continue;

                // ACK is defined as an NLMSG_ERROR with .error = 0
                if (netlinkMessage->nlmsg_type == NLMSG_ERROR) {
                    nlmsgerr errorMessage{};
                    memcpy(&errorMessage, NLMSG_DATA(netlinkMessage), sizeof(errorMessage));
                    // Success!
                    if(errorMessage.error == 0) {
                        return;
                    }
                    throw RequestFailed("Not acknowledged with error: " + std::to_string(errorMessage.error));
                }

                // Addressed to us but with non-ACK
                throw RequestFailed("Unexpected non-acknowledgement received of type: " + std::to_string(netlinkMessage->nlmsg_type));                
            }
        }
    }

    void receive_datagram(int controlSocket, std::vector<std::byte> &buffer) {
        // We want to re-assemble the message here
        sockaddr_nl sender{};
        iovec payload{};
        msghdr message{};
        message.msg_name = &sender;
        message.msg_namelen = sizeof(sender);
        message.msg_iov = &payload;
        message.msg_iovlen = 1;

        // Peek into the receive queue to know how much memory we need in buffer
        buffer.resize(1);
        payload.iov_base = buffer.data();
        payload.iov_len  = 1;

        // MSG_PEEK = dont remove from receive queue, MSG_TRUNC = report full length, not just bytes copied to iov
        int recvValue = recvmsg(controlSocket, &message, MSG_PEEK | MSG_TRUNC);

        if(recvValue < 0) {
            throw ReceiveFailed("Could not peek into the receive queue with error code: " + std::to_string(recvValue));
        }

        size_t payloadSize = static_cast<size_t>(recvValue);
        
        // Logical size of buffer must now be payloadSize
        buffer.resize(payloadSize);

        // Set the payload to go into buffer
        payload.iov_base = buffer.data();
        payload.iov_len = payloadSize;

        recvValue = recvmsg(controlSocket, &message, 0);
        if(recvValue < 0) {
            throw ReceiveFailed("Could not read from the receive queue with error code: " + std::to_string(recvValue));
        }

        // Ensure that the response is from the kernel and read it into buffer
        if(sender.nl_pid != 0) {
            throw ReceiveFailed("Got communication from unexpected process with pid: " + std::to_string(sender.nl_pid));
        }
    }
}