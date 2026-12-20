#pragma once
#include <windows.h>
#include <bcrypt.h>
#include <string>
#include <vector>
#include <cstdint>
#include "json_scan.h"

namespace campus {
using std::string;
using std::wstring;

inline string field(const string& json, const char* key) {
    std::vector<char> buf(json.size()+1);
    j_get_str(json.c_str(),key,buf.data(),buf.size());
    return buf.data();
}

inline string quote(const string& value) {
    string s = "\"";
    for (unsigned char c : value) {
        if (c == '"' || c == '\\') s += '\\';
        if (c < 32) {
            char escape[7];
            snprintf(escape,sizeof escape,"\\u%04x",c);
            s += escape;
        } else s += c;
    }
    return s+'"';
}

inline string escape(const string& value) {
    const char* hex = "0123456789ABCDEF";
    string s;
    for (unsigned char c : value) {
        if ((c>='A' && c<='Z') || (c>='a' && c<='z') || (c>='0' && c<='9') ||
            c=='-' || c=='_' || c=='.' || c=='~') s += c;
        else { s += '%'; s += hex[c>>4]; s += hex[c&15]; }
    }
    return s;
}

// SRUN uses HMAC-MD5 and SHA-1 as wire formats. Delegate both to Windows CNG.
inline string digest(LPCWSTR algorithm, const string& data, const string& key = {}) {
    BCRYPT_ALG_HANDLE provider = nullptr;
    if (BCryptOpenAlgorithmProvider(&provider,algorithm,nullptr,
        key.empty()?0:BCRYPT_ALG_HANDLE_HMAC_FLAG) < 0) return {};
    ULONG len = 0, written = 0;
    BYTE bytes[64];
    string result;
    if (BCryptGetProperty(provider,BCRYPT_HASH_LENGTH,(PUCHAR)&len,sizeof len,&written,0)>=0 &&
        len<=sizeof bytes && BCryptHash(provider,key.empty()?nullptr:(PUCHAR)key.data(),
            (ULONG)key.size(),(PUCHAR)data.data(),(ULONG)data.size(),bytes,len)>=0) {
        const char* digits = "0123456789abcdef";
        for (ULONG i=0; i<len; ++i) {
            result += digits[bytes[i]>>4];
            result += digits[bytes[i]&15];
        }
    }
    BCryptCloseAlgorithmProvider(provider,0);
    return result;
}

// SRBX1 framing: little-endian words, original byte count, protocol alphabet.
inline string srunInfo(const string& payload, const string& token) {
    if (token.size()<16 || payload.empty()) return {};
    std::vector<uint32_t> data((payload.size()+3)/4+1);
    memcpy(data.data(),payload.data(),payload.size());
    data.back() = (uint32_t)payload.size();
    uint32_t key[4];
    memcpy(key,token.data(),sizeof key);
    uint32_t z=data.back(), sum=0;
    for (size_t rounds=6+52/data.size(); rounds; --rounds) {
        sum += 0x9e3779b9U;
        for (size_t i=0; i<data.size(); ++i) {
            uint32_t y=data[(i+1)%data.size()];
            uint32_t delta=((z>>5)^(y<<2)) + ((y>>3)^(z<<4)^(sum^y)) +
                           (key[(i&3)^((sum>>2)&3)]^z);
            z = data[i] += delta;
        }
    }
    static constexpr char alphabet[] =
        "LVoJPiCN2R8G90yg+hmFHuacZ1OWMnrsSTXkYpUq/3dlbfKwv6xztjI7DeBE45QA";
    const auto* bytes = reinterpret_cast<const BYTE*>(data.data());
    const size_t count=data.size()*4;
    string encoded="{SRBX1}";
    for (size_t i=0; i<count; i+=3) {
        unsigned n=bytes[i]<<16;
        if (i+1<count) n |= bytes[i+1]<<8;
        if (i+2<count) n |= bytes[i+2];
        encoded += alphabet[n>>18];
        encoded += alphabet[(n>>12)&63];
        encoded += i+1<count ? alphabet[(n>>6)&63] : '=';
        encoded += i+2<count ? alphabet[n&63] : '=';
    }
    return encoded;
}

inline string srunQuery(const string& user, const string& pass, const string& ip,
                        const string& ac, const string& token) {
    string info = srunInfo("{\"username\":"+quote(user)+",\"password\":"+quote(pass)+
        ",\"ip\":"+quote(ip)+",\"acid\":"+quote(ac)+",\"enc_ver\":\"srun_bx1\"}",token);
    string mac = digest(BCRYPT_MD5_ALGORITHM,pass,token);
    if (info.empty() || mac.empty()) return {};
    string check = digest(BCRYPT_SHA1_ALGORITHM,token+user+token+mac+token+ac+token+ip+
                          token+"200"+token+"1"+token+info);
    if (check.empty()) return {};
    return "/cgi-bin/srun_portal?callback=kwifi&action=login&username="+escape(user)+
        "&password=%7BMD5%7D"+mac+"&ac_id="+ac+"&ip="+escape(ip)+"&chksum="+check+
        "&info="+escape(info)+"&n=200&type=1&os=Windows&name=Windows&double_stack=0";
}
} // namespace campus
