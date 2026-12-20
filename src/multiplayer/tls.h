#pragma once
namespace mp {
struct DownloadTLS;
void closeTLS(DownloadTLS*& tls);
// Pump a single nonblocking step on the already validated TCP socket.
// A successful call with count == -1 needs another tick.
const char* transferTLS(DownloadTLS*& tls,int fd,const char* host,const char* request,
                        unsigned char* buffer,unsigned capacity,int& count);
}
