#include "tls.h"
#include <cstdio>
#include <initializer_list>
#include <mbedtls/ssl.h>
#include <mbedtls/ctr_drbg.h>
#include <mbedtls/entropy.h>
#include <psa/crypto.h>
#include <cstdlib>
#include <cstring>
#include <new>
#ifdef __vita__
#include <psp2/kernel/rng.h>
#include <psp2/kernel/threadmgr.h>
#include <atomic>
namespace {
std::atomic_flag tlsBusy=ATOMIC_FLAG_INIT;
struct TLSGuard {
    TLSGuard() { while (tlsBusy.test_and_set(std::memory_order_acquire)) sceKernelDelayThread(500); }
    ~TLSGuard() { tlsBusy.clear(std::memory_order_release); }
};
}
#include <psp2/kernel/processmgr.h>
extern "C" mbedtls_ms_time_t mbedtls_ms_time() { return sceKernelGetProcessTimeWide()/1000; }
#include <psp2/net/net.h>
#else
#include <cerrno>
#include <sys/socket.h>
#ifdef __SWITCH__
#include <switch.h>
// The browser, radio and model downloader share the PSA state and CA chain.
// Lock one nonblocking step at a time, never a complete transfer.
namespace {
Mutex tlsMutex{};
struct TLSGuard {
    TLSGuard() { mutexLock(&tlsMutex); }
    ~TLSGuard() { mutexUnlock(&tlsMutex); }
};
}
extern "C" mbedtls_ms_time_t mbedtls_ms_time() { return armTicksToNs(armGetSystemTick())/1000000; }
#elif defined(__3DS__)
#include <3ds.h>
extern "C" mbedtls_ms_time_t mbedtls_ms_time() { return osGetTime(); }
#endif
#endif

#if defined(__vita__) || defined(__3DS__) || defined(__SWITCH__) || defined(__ANDROID__)
#include "build/tls/roots.h"
#endif
#if defined(__vita__) || defined(__3DS__) || defined(__SWITCH__)
extern "C" int mbedtls_hardware_poll(void*,unsigned char* out,size_t length,size_t* written) {
    *written=0;
    const size_t n=length>64 ? 64 : length;
#ifdef __SWITCH__
    if (R_FAILED(csrngInitialize())) return MBEDTLS_ERR_ENTROPY_SOURCE_FAILED;
    Result result=csrngGetRandomBytes(out,n);
    csrngExit();
    if (R_FAILED(result)) return MBEDTLS_ERR_ENTROPY_SOURCE_FAILED;
#elif defined(__vita__)
    if (sceKernelGetRandomNumber(out,n)<0) return MBEDTLS_ERR_ENTROPY_SOURCE_FAILED;
#else
    if (R_FAILED(psInit())) return MBEDTLS_ERR_ENTROPY_SOURCE_FAILED;
    Result result=PS_GenerateRandomBytes(out,n);
    psExit();
    if (R_FAILED(result)) return MBEDTLS_ERR_ENTROPY_SOURCE_FAILED;
#endif
    *written=n;
    return 0;
}
#endif

namespace mp {
namespace {
// Parse the CA list once, never use a certificate supplied by a game server.
struct Trust {
    mbedtls_x509_crt chain;
    bool ready=false;
    Trust() {
        mbedtls_x509_crt_init(&chain);
        if (psa_crypto_init()!=PSA_SUCCESS) return;
#if defined(__vita__) || defined(__3DS__) || defined(__SWITCH__) || defined(__ANDROID__)
        int rc=mbedtls_x509_crt_parse(&chain,roots,sizeof roots);
#else
        const char* path=getenv("SSL_CERT_FILE");
        if (!path || !*path) {
            for (auto file:{"/etc/ssl/cert.pem","/etc/ssl/certs/ca-certificates.crt","/etc/pki/tls/certs/ca-bundle.crt"}) {
                if (auto* f=fopen(file,"rb")) { fclose(f); path=file; break; }
            }
        }
        if (!path || !*path) return;
        int rc=mbedtls_x509_crt_parse_file(&chain,path);
#endif
        ready=rc>=0 && chain.raw.p;
    }
    ~Trust() { mbedtls_x509_crt_free(&chain); }
};

int socketIO(int fd,const unsigned char* src,unsigned char* dst,size_t n) {
    int retry=src ? MBEDTLS_ERR_SSL_WANT_WRITE : MBEDTLS_ERR_SSL_WANT_READ;
#ifdef __vita__
    int r=src ? sceNetSend(fd,src,n,0) : sceNetRecv(fd,dst,n,0);
    if (unsigned(r)==SCE_NET_ERROR_EWOULDBLOCK || unsigned(r)==SCE_NET_ERROR_EINTR ||
        (src && unsigned(r)==SCE_NET_ERROR_ENOTCONN)) return retry;
#else
    int flags=0;
#if defined(MSG_NOSIGNAL) && !defined(__SWITCH__)
    flags=MSG_NOSIGNAL;
#endif
    int r=src ? send(fd,src,n,flags) : recv(fd,dst,n,0);
    if (r<0 && (errno==EAGAIN || errno==EWOULDBLOCK || errno==EINTR || (src && errno==ENOTCONN)))
        return retry;
#endif
    return r<0 ? MBEDTLS_ERR_SSL_INTERNAL_ERROR : r;
}
}

struct DownloadTLS {
    mbedtls_ssl_context ssl;
    mbedtls_ssl_config config;
    mbedtls_ctr_drbg_context random;
    mbedtls_entropy_context entropy;
    int socket;
    bool connected=false;
    explicit DownloadTLS(int fd):socket(fd) {
        mbedtls_ssl_init(&ssl);
        mbedtls_ssl_config_init(&config);
        mbedtls_ctr_drbg_init(&random);
        mbedtls_entropy_init(&entropy);
    }
    ~DownloadTLS() {
        mbedtls_ssl_free(&ssl);
        mbedtls_ssl_config_free(&config);
        mbedtls_ctr_drbg_free(&random);
        mbedtls_entropy_free(&entropy);
    }
    const char* setup(const char* host) {
        static Trust trust;
        if (!trust.ready) return "DL TLS CA ERROR";
        if (mbedtls_ctr_drbg_seed(&random,mbedtls_entropy_func,&entropy,nullptr,0) ||
            mbedtls_ssl_config_defaults(&config,MBEDTLS_SSL_IS_CLIENT,MBEDTLS_SSL_TRANSPORT_STREAM,
                                        MBEDTLS_SSL_PRESET_DEFAULT)) return "DL TLS INIT ERROR";
        mbedtls_ssl_conf_authmode(&config,MBEDTLS_SSL_VERIFY_REQUIRED);
        mbedtls_ssl_conf_ca_chain(&config,&trust.chain,nullptr);
        mbedtls_ssl_conf_rng(&config,mbedtls_ctr_drbg_random,&random);
        if (mbedtls_ssl_setup(&ssl,&config) || mbedtls_ssl_set_hostname(&ssl,host)) return "DL TLS SETUP ERROR";
        mbedtls_ssl_set_bio(&ssl,&socket,
            [](void* p,const unsigned char* b,size_t n){ return socketIO(*static_cast<int*>(p),b,nullptr,n); },
            [](void* p,unsigned char* b,size_t n){ return socketIO(*static_cast<int*>(p),nullptr,b,n); },nullptr);
        return nullptr;
    }
};

void closeTLS(DownloadTLS*& tls) {
#if defined(__SWITCH__) || defined(__vita__)
    TLSGuard guard;
#endif
    delete tls;
    tls=nullptr;
}

const char* transferTLS(DownloadTLS*& tls,int fd,const char* host,const char* request,
                        unsigned char* buffer,unsigned capacity,int& count) {
#if defined(__SWITCH__) || defined(__vita__)
    TLSGuard guard;
#endif
    count=-1;
    if (!tls) {
        tls=new(std::nothrow) DownloadTLS(fd);
        if (!tls) return "DL TLS MEMORY ERROR";
        if (auto error=tls->setup(host)) return error;
    }
    int rc;
    if (!tls->connected) {
        rc=mbedtls_ssl_handshake(&tls->ssl);
        if (!rc) {
            if (mbedtls_ssl_get_verify_result(&tls->ssl)) return "DL TLS CERTIFICATE ERROR";
            tls->connected=true;
            return nullptr;
        }
    } else if (request) {
        rc=mbedtls_ssl_write(&tls->ssl,reinterpret_cast<const unsigned char*>(request),strlen(request));
    } else {
        rc=mbedtls_ssl_read(&tls->ssl,buffer,capacity);
        if (rc==MBEDTLS_ERR_SSL_PEER_CLOSE_NOTIFY) rc=0;
    }
    if (rc==MBEDTLS_ERR_SSL_WANT_READ || rc==MBEDTLS_ERR_SSL_WANT_WRITE) return nullptr;
    if (rc==MBEDTLS_ERR_X509_CERT_VERIFY_FAILED) return "DL TLS CERTIFICATE ERROR";
    if (rc<0) return "DL TLS ERROR";
    count=rc;
    return nullptr;
}
}
