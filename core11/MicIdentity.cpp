#include "MicIdentity.h"
#include <mbedtls/ctr_drbg.h>
#include <mbedtls/entropy.h>
#include <mbedtls/oid.h>
#include <mbedtls/platform_util.h>
#include <mbedtls/sha256.h>
#include <mbedtls/x509_crt.h>
#include <array>
#include <memory>
#include <ctime>
#include <fstream>
#include <stdexcept>
#ifdef __SWITCH__
#include <sys/socket.h>
#include <arpa/inet.h>
#else
#include <winsock2.h>
#include <ws2tcpip.h>
#endif

namespace Core11::Cast {
namespace {
namespace fs = std::filesystem;
void check(int result) {
    if (result != 0) throw std::runtime_error("Microphone certificate error " + std::to_string(result));
}

template<class T, void (*Init)(T*), void (*Free)(T*)>
struct Scoped {
    T value;
    Scoped() { Init(&value); }
    ~Scoped() { Free(&value); }
    Scoped(const Scoped&) = delete;
};
using Key = Scoped<mbedtls_pk_context,mbedtls_pk_init,mbedtls_pk_free>;
using Certificate = Scoped<mbedtls_x509_crt,mbedtls_x509_crt_init,mbedtls_x509_crt_free>;

struct Random {
    Scoped<mbedtls_entropy_context,mbedtls_entropy_init,mbedtls_entropy_free> entropy;
    Scoped<mbedtls_ctr_drbg_context,mbedtls_ctr_drbg_init,mbedtls_ctr_drbg_free> drbg;
    Random() {
        check(mbedtls_ctr_drbg_seed(&drbg.value,mbedtls_entropy_func,&entropy.value,nullptr,0));
    }
    void generate(Key& key) {
        check(mbedtls_pk_setup(&key.value,mbedtls_pk_info_from_type(MBEDTLS_PK_ECKEY)));
        check(mbedtls_ecp_gen_key(MBEDTLS_ECP_DP_SECP256R1,mbedtls_pk_ec(key.value),
                                   mbedtls_ctr_drbg_random,&drbg.value));
    }
};

std::string date(std::time_t time) {
    char text[16]{};
    std::tm utc{};
#ifdef _WIN32
    if (gmtime_s(&utc,&time) != 0)
#else
    if (!gmtime_r(&time,&utc))
#endif
        throw std::runtime_error("Invalid clock");
    if (!std::strftime(text,sizeof(text),"%Y%m%d%H%M%S",&utc)) throw std::runtime_error("Invalid date");
    return text;
}

std::string issue(Random& random, Key& issuer, Key& subject, const std::string& ip,
                  const std::string& authority) {
    const bool ca = &subject == &issuer;
    Scoped<mbedtls_x509write_cert,mbedtls_x509write_crt_init,mbedtls_x509write_crt_free> cert;
    auto* c = &cert.value;
    mbedtls_x509write_crt_set_version(c,MBEDTLS_X509_CRT_VERSION_3);
    mbedtls_x509write_crt_set_md_alg(c,MBEDTLS_MD_SHA256);
    mbedtls_x509write_crt_set_issuer_key(c,&issuer.value);
    mbedtls_x509write_crt_set_subject_key(c,&subject.value);
    check(mbedtls_x509write_crt_set_issuer_name(c,authority.c_str()));
    check(mbedtls_x509write_crt_set_subject_name(c,ca ? authority.c_str() : "CN=WoPlay Microphone"));
    unsigned char serial[16]{};
    check(mbedtls_ctr_drbg_random(&random.drbg.value,serial,sizeof(serial)));
    serial[0] = (serial[0] & 0x7f) | 1;
    check(mbedtls_x509write_crt_set_serial_raw(c,serial,sizeof(serial)));
    const auto now = std::time(nullptr);
    check(mbedtls_x509write_crt_set_validity(c,date(now-86400).c_str(),
                                              date(now+(ca?370:365)*86400).c_str()));
    check(mbedtls_x509write_crt_set_basic_constraints(c,ca,ca?0:-1));
    check(mbedtls_x509write_crt_set_key_usage(c,ca?MBEDTLS_X509_KU_KEY_CERT_SIGN|MBEDTLS_X509_KU_CRL_SIGN:
                                                  MBEDTLS_X509_KU_DIGITAL_SIGNATURE));
    check(mbedtls_x509write_crt_set_subject_key_identifier(c));
    check(mbedtls_x509write_crt_set_authority_key_identifier(c));
    if (!ca) {
        // DER GeneralNames with a single [7] iPAddress in network order.
        unsigned char san[]{0x30,6,0x87,4,0,0,0,0};
        if (inet_pton(AF_INET,ip.c_str(),san+4)!=1) throw std::runtime_error("Invalid IPv4 address");
        check(mbedtls_x509write_crt_set_extension(c,MBEDTLS_OID_SUBJECT_ALT_NAME,
            MBEDTLS_OID_SIZE(MBEDTLS_OID_SUBJECT_ALT_NAME),0,san,sizeof(san)));
        unsigned char serverAuth[] = MBEDTLS_OID_SERVER_AUTH;
        mbedtls_asn1_sequence eku{};
        eku.buf={MBEDTLS_ASN1_OID,sizeof(serverAuth)-1,serverAuth};
        check(mbedtls_x509write_crt_set_ext_key_usage(c,&eku));
    }
    std::array<unsigned char,2048> bytes{};
    if (ca) {
        const int count=mbedtls_x509write_crt_der(c,bytes.data(),bytes.size(),
                                                  mbedtls_ctr_drbg_random,&random.drbg.value);
        if (count<=0) throw std::runtime_error("Cannot create microphone root");
        return {reinterpret_cast<char*>(bytes.data()+bytes.size()-count),static_cast<size_t>(count)};
    }
    check(mbedtls_x509write_crt_pem(c,bytes.data(),bytes.size(),mbedtls_ctr_drbg_random,&random.drbg.value));
    return reinterpret_cast<char*>(bytes.data());
}

std::string hex(const unsigned char* p,size_t size) {
    const char digits[]="0123456789ABCDEF";
    std::string text;
    for (size_t i=0;i<size;++i) {
        text+=digits[p[i]>>4];
        text+=digits[p[i]&15];
    }
    return text;
}

void create(MicIdentity& id, const std::string& ip, Random& random) {
    Key root, server;
    random.generate(root);
    random.generate(server);
    unsigned char nonce[6];
    check(mbedtls_ctr_drbg_random(&random.drbg.value,nonce,sizeof(nonce)));
    const std::string authority="CN=WoPlay Mic "+hex(nonce,sizeof(nonce));
    id.publicRoot=issue(random,root,root,ip,authority);
    id.leafPem=issue(random,root,server,ip,authority);
    // Only the key for this IP is persisted. Never export the CA signing key.
    std::array<unsigned char,1024> buffer{};
    const int rc=mbedtls_pk_write_key_pem(&server.value,buffer.data(),buffer.size());
    if (rc==0) id.keyPem=reinterpret_cast<char*>(buffer.data());
    mbedtls_platform_zeroize(buffer.data(),buffer.size());
    check(rc);
}

bool valid(const MicIdentity& id, const std::string& ip, Random& random) {
    Certificate ca, server;
    Key key;
    auto bytes=[](const std::string& s){return reinterpret_cast<const unsigned char*>(s.c_str());};
    uint32_t flags{};
    return mbedtls_x509_crt_parse_der(&ca.value,bytes(id.publicRoot),id.publicRoot.size())==0 &&
           mbedtls_x509_crt_get_ca_istrue(&ca.value) && ca.value.raw.len==id.publicRoot.size() &&
           mbedtls_x509_crt_parse(&server.value,bytes(id.leafPem),id.leafPem.size()+1)==0 &&
           !mbedtls_x509_crt_get_ca_istrue(&server.value) && !server.value.next &&
           mbedtls_x509_crt_verify(&server.value,&ca.value,nullptr,ip.c_str(),&flags,nullptr,nullptr)==0 &&
           mbedtls_pk_parse_key(&key.value,bytes(id.keyPem),id.keyPem.size()+1,nullptr,0,
                                mbedtls_ctr_drbg_random,&random.drbg.value)==0 &&
           mbedtls_pk_check_pair(&server.value.pk,&key.value,mbedtls_ctr_drbg_random,&random.drbg.value)==0;
}

bool restore(const fs::path& file, MicIdentity& id) {
    std::ifstream in(file,std::ios::binary);
    for (auto* field : {&id.publicRoot,&id.leafPem,&id.keyPem}) {
        uint16_t size{};
        if (!in.read(reinterpret_cast<char*>(&size),sizeof(size)) || !size || size>2048) return false;
        field->resize(size);
        if (!in.read(field->data(),size)) return false;
    }
    return in.peek()==EOF;
}
}

MicIdentity::~MicIdentity() {
    mbedtls_platform_zeroize(keyPem.data(),keyPem.size());
}

void MicIdentity::load(const fs::path& directory,const std::string& ipv4) {
    std::array<unsigned char,4> ip{};
    if (inet_pton(AF_INET,ipv4.c_str(),ip.data())!=1) throw std::runtime_error("Invalid microphone IP");
    const auto file=directory/(ipv4+".bin");
    // The mbedTLS entropy context can exceed a Switch application thread's stack.
    auto random=std::make_unique<Random>();
    if (!restore(file,*this) || !valid(*this,ipv4,*random)) {
        mbedtls_platform_zeroize(keyPem.data(),keyPem.size());
        create(*this,ipv4,*random);
        if (!valid(*this,ipv4,*random)) throw std::runtime_error("Microphone certificate validation failed");
        fs::create_directories(directory);
        auto pending=file;
        pending+=".new";
        std::ofstream out(pending,std::ios::binary|std::ios::trunc);
        for (const auto* field : {&publicRoot,&leafPem,&keyPem}) {
            const auto size=static_cast<uint16_t>(field->size());
            out.write(reinterpret_cast<const char*>(&size),sizeof(size));
            out.write(field->data(),size);
        }
        out.close();
        if (!out) throw std::runtime_error("Cannot persist microphone identity");
        if (fs::exists(file)) fs::remove(file);
        fs::rename(pending,file);
    }
    unsigned char digest[32];
    check(mbedtls_sha256(reinterpret_cast<const unsigned char*>(publicRoot.data()),publicRoot.size(),digest,0));
    fingerprint=hex(digest,sizeof(digest));
}
}
