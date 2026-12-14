#pragma once
// Experimental native TPAP (suite 1 / AES-128-CCM) for ESP32 Arduino 3.x.
// NOT VALIDATED ON A TP15. Requires ArduinoJson >= 7.
// Based on the published TPAP SPAKE2+ interoperability implementation:
// https://github.com/TA2k/ioBroker.tapo
// MIT License
// 
// Copyright (c) 2024-2030 TA2k <tombox2020@gmail.com>
// 
// Permission is hereby granted, free of charge, to any person obtaining a copy
// of this software and associated documentation files (the "Software"), to deal
// in the Software without restriction, including without limitation the rights
// to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
// copies of the Software, and to permit persons to whom the Software is
// furnished to do so, subject to the following conditions:
// 
// The above copyright notice and this permission notice shall be included in all
// copies or substantial portions of the Software.
// 
// THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
// IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
// FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
// AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
// LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
// OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
// SOFTWARE.
#include <WiFi.h>
#include <esp_system.h>
#include <cstring>
#include <cstdio>
#include <HTTPClient.h>
#include <NetworkClientSecure.h>
#include <ArduinoJson.h>
#include <vector>
#include <mbedtls/base64.h>
#include <mbedtls/ccm.h>
#include <mbedtls/ecp.h>
#include <mbedtls/md.h>
#include <mbedtls/hkdf.h>
#include <mbedtls/pkcs5.h>

class TpapDirect {
  String ip_, user_, pass_, stok_, error_, baseUrl_;
  uint8_t aesKey_[16] = {0}, nonce_[12] = {0};
  uint32_t seq_ = 0;
  bool ready_ = false;
  static int rng(void *, unsigned char *b, size_t n) {
    esp_fill_random(b, n);
    return 0;
  }
  static String b64(const uint8_t *p, size_t n) {
    size_t outlen=0;
    std::vector<uint8_t> out((n*4)/3+16,0);
    if(mbedtls_base64_encode(out.data(),out.size(),&outlen,p,n))return "";
    return String((const char*)out.data()).substring(0,outlen);
  }
  static bool un64(const String &s,std::vector<uint8_t>&o) {
    size_t n=0;
    o.resize(s.length()*3/4+8);
    int rc=mbedtls_base64_decode(o.data(),o.size(),&n,(const uint8_t*)s.c_str(),s.length());
    if(rc)return false;
    o.resize(n);return true;
  }
  static bool hexDecode(const char *s,std::vector<uint8_t>&v) {
    if(strlen(s)%2)return false;
    v.resize(strlen(s)/2);
    for(size_t i=0;i<v.size();i++){
      unsigned int b; if(sscanf(s+i*2,"%2x",&b)!=1)return false;v[i]=b;
    }
    return true;
  }
  static void addPiece(std::vector<uint8_t>&dst,const uint8_t *buf,size_t n) {
    uint64_t len=n;
    for(int i=0;i<8;i++){dst.push_back(len&255);len>>=8;}
    if(n)dst.insert(dst.end(),buf,buf+n);
  }
  static bool digest(const uint8_t*data,size_t len,uint8_t*out,mbedtls_md_type_t alg=MBEDTLS_MD_SHA256) {
    auto md=mbedtls_md_info_from_type(alg);
    return md && mbedtls_md(md,data,len,out)==0;
  }
  static bool hkdf(const uint8_t*ikm,size_t ikmLen,const char*salt,const char*info,uint8_t*out,size_t n) {
    auto md=mbedtls_md_info_from_type(MBEDTLS_MD_SHA256);
    return mbedtls_hkdf(md,(const uint8_t*)salt,strlen(salt),ikm,ikmLen,(const uint8_t*)info,strlen(info),out,n)==0;
  }
  static bool hkdfNoSalt(const uint8_t*ikm,size_t ikmLen,const char*info,uint8_t*out,size_t n) {
    // HKDF extract with a zero-filled salt. RFC 5869.
    uint8_t zeros[64]={0};
    auto md=mbedtls_md_info_from_type(MBEDTLS_MD_SHA256);
    return mbedtls_hkdf(md,zeros,n,ikm,ikmLen,(const uint8_t*)info,strlen(info),out,n)==0;
  }
  static bool hmac(const uint8_t*k,size_t kl,const uint8_t*d,size_t dl,uint8_t out[32]) {
    auto md=mbedtls_md_info_from_type(MBEDTLS_MD_SHA256);
    return mbedtls_md_hmac(md,k,kl,d,dl,out)==0;
  }
  static bool readP256Point(mbedtls_ecp_group &g,mbedtls_ecp_point &p,const std::vector<uint8_t>&encoded) {
    if(encoded.size()==65 && encoded[0]==4)
      return mbedtls_ecp_point_read_binary(&g,&p,encoded.data(),encoded.size())==0 &&
             mbedtls_ecp_check_pubkey(&g,&p)==0;
    if(encoded.size()!=33 || (encoded[0]!=2 && encoded[0]!=3))return false;
    // Recover y from compressed P-256 point: y²=x³-3x+b (mod p).
    // P-256 prime is 3 mod 4, so sqrt(a)=a^((p+1)/4) mod p.
    mbedtls_mpi x,y,rhs,tmp,exponent,check;
    for(auto*q:{&x,&y,&rhs,&tmp,&exponent,&check})mbedtls_mpi_init(q);
    bool ok=mbedtls_mpi_read_binary(&x,encoded.data()+1,32)==0 &&
      mbedtls_mpi_cmp_mpi(&x,&g.P)<0 &&
      mbedtls_mpi_mul_mpi(&tmp,&x,&x)==0 &&
      mbedtls_mpi_mod_mpi(&tmp,&tmp,&g.P)==0 &&
      mbedtls_mpi_mul_mpi(&rhs,&tmp,&x)==0 &&
      mbedtls_mpi_sub_mpi(&rhs,&rhs,&x)==0 &&
      mbedtls_mpi_sub_mpi(&rhs,&rhs,&x)==0 &&
      mbedtls_mpi_sub_mpi(&rhs,&rhs,&x)==0 &&
      mbedtls_mpi_add_mpi(&rhs,&rhs,&g.B)==0 &&
      mbedtls_mpi_mod_mpi(&rhs,&rhs,&g.P)==0 &&
      mbedtls_mpi_add_int(&exponent,&g.P,1)==0 &&
      mbedtls_mpi_shift_r(&exponent,2)==0 &&
      mbedtls_mpi_exp_mod(&y,&rhs,&exponent,&g.P,nullptr)==0 &&
      mbedtls_mpi_mul_mpi(&check,&y,&y)==0 &&
      mbedtls_mpi_mod_mpi(&check,&check,&g.P)==0 &&
      mbedtls_mpi_cmp_mpi(&check,&rhs)==0;
    if(ok && mbedtls_mpi_get_bit(&y,0)!=(encoded[0]&1))
      ok=mbedtls_mpi_sub_mpi(&y,&g.P,&y)==0;
    uint8_t raw[65]={4};
    if(ok)ok=mbedtls_mpi_write_binary(&x,raw+1,32)==0 &&
                mbedtls_mpi_write_binary(&y,raw+33,32)==0 &&
                mbedtls_ecp_point_read_binary(&g,&p,raw,sizeof(raw))==0 &&
                mbedtls_ecp_check_pubkey(&g,&p)==0;
    for(auto*q:{&x,&y,&rhs,&tmp,&exponent,&check})mbedtls_mpi_free(q);
    return ok;
  }
  bool postJson(const String&url,const String&payload,JsonDocument&response) {
    HTTPClient http;
    http.setConnectTimeout(2500);
    http.setTimeout(3500);
    NetworkClientSecure secure;
    if(url.startsWith("https://")) secure.setInsecure(); // TPAP authenticates payload separately
    if(!(url.startsWith("https://") ? http.begin(secure,url) : http.begin(url))){
      error_="HTTP begin failed";return false;
    }
    http.addHeader("Content-Type","application/json; charset=UTF-8");
    int code=http.POST((uint8_t*)payload.c_str(),payload.length());
    String reply=code>0?http.getString():"";
    http.end();
    if(code!=200){error_="HTTP "+String(code);return false;}
    auto e=deserializeJson(response,reply);
    if(e){error_="Invalid JSON response";return false;}
    if(response["error_code"].as<int>()!=0){
      error_="Device error "+String(response["error_code"].as<int>());return false;
    }
    return true;
  }
  bool postEncrypted(const String&payload,String&answer){
    if(!ready_)return false;
    uint32_t s=seq_++;
    uint8_t iv[12];memcpy(iv,nonce_,12);
    for(int i=0;i<4;i++)iv[8+i]=(s>>(24-i*8))&255;
    std::vector<uint8_t> frame(4+payload.length()+16);
    for(int i=0;i<4;i++)frame[i]=(s>>(24-i*8))&255;
    mbedtls_ccm_context ctx;mbedtls_ccm_init(&ctx);
    bool ok=mbedtls_ccm_setkey(&ctx,MBEDTLS_CIPHER_ID_AES,aesKey_,128)==0 &&
      mbedtls_ccm_encrypt_and_tag(&ctx,payload.length(),iv,12,nullptr,0,
        (const uint8_t*)payload.c_str(),frame.data()+4,frame.data()+4+payload.length(),16)==0;
    mbedtls_ccm_free(&ctx);
    if(!ok){error_="AES-CCM encrypt failed";return false;}
    HTTPClient http;http.setConnectTimeout(2500);
    http.setTimeout(3500);
    String url=baseUrl_+"/stok="+stok_+"/ds";
    NetworkClientSecure secure;
    if(url.startsWith("https://")) secure.setInsecure();
    if(!(url.startsWith("https://") ? http.begin(secure,url) : http.begin(url))){
      error_="DS HTTP begin failed";return false;
    }
    http.addHeader("Content-Type","application/octet-stream");
    int code=http.POST(frame.data(),frame.size());
    std::vector<uint8_t> response;
    if(code>0){
      auto* stream=http.getStreamPtr();
      int n=http.getSize();
      if(n>0 && n<8192){
        response.resize(n);
        size_t got=0;
        while(got<(size_t)n){
          int k=stream->readBytes(response.data()+got,n-got);
          if(k<=0)break;got+=k;
        }
        if(got!=(size_t)n)response.clear();
      }
    }
    http.end();
    if(code!=200){error_="DS HTTP "+String(code);ready_=false;return false;}
    if(response.size()<20){error_="Incomplete DS frame";ready_=false;return false;}
    uint32_t rs=0;for(int i=0;i<4;i++)rs=(rs<<8)|response[i];
    if(rs!=s){error_="TPAP response sequence mismatch";ready_=false;return false;}
    memcpy(iv,nonce_,12);
    for(int i=0;i<4;i++)iv[8+i]=(rs>>(24-i*8))&255;
    size_t plen=response.size()-20;
    std::vector<uint8_t> plain(plen+1,0);
    mbedtls_ccm_init(&ctx);
    ok=mbedtls_ccm_setkey(&ctx,MBEDTLS_CIPHER_ID_AES,aesKey_,128)==0 &&
      mbedtls_ccm_auth_decrypt(&ctx,plen,iv,12,nullptr,0,response.data()+4,
             plain.data(),response.data()+4+plen,16)==0;
    mbedtls_ccm_free(&ctx);
    if(!ok){error_="AES-CCM authenticate failed";ready_=false;return false;}
    answer=String((char*)plain.data());
    return true;
  }
public:
  const String& error()const{return error_;}
  bool begin(const char*ip,const char*user,const char*pass){
    ready_=false;error_="";ip_=ip;user_=user;pass_=pass;
    // TPAP SPAKE2+ suite 1: SHA256, P-256, AES-128-CCM.
    // Query TPAP announcement, including the device's required port and TLS mode.
    JsonDocument discover,discovery;
    discover["method"]="login";
    discover["params"]["sub_method"]="discover";
    String request;serializeJson(discover,request);
    Serial.println("TPAP discover");
    if(!postJson("http://"+ip_+"/",request,discovery))return false;
    JsonVariant tpap=discovery["result"]["tpap"];
    if(tpap.isNull()){error_="TPAP not announced";return false;}
    bool has2=false,has0=false;
    for(JsonVariant v: tpap["pake"].as<JsonArray>()){
      if(v.as<int>()==2)has2=true;
      if(v.as<int>()==0)has0=true;
    }
    if(!has2||has0){error_="Unsupported TPAP passcode type";return false;}
    int tls=tpap["tls"].as<int>();
    int port=tpap["port"].as<int>();
    if((tls!=0&&tls!=1)||port<1||port>65535){
      error_="Unsupported TPAP TLS/port announcement";return false;
    }
    baseUrl_=(tls==0?"http://":"https://")+ip_+":"+String(port);
    uint8_t ur[32];esp_fill_random(ur,32);
    uint8_t uh[16];digest((const uint8_t*)"admin",5,uh,MBEDTLS_MD_MD5);
    char hash[33];for(int i=0;i<16;i++)sprintf(hash+i*2,"%02x",uh[i]);
    JsonDocument req;
    req["method"]="login";
    auto par=req["params"].to<JsonObject>();
    par["sub_method"]="pake_register";
    Serial.println("TPAP pake_register");
    par["username"]=hash;
    par["user_random"]=b64(ur,32);
    par["cipher_suites"].to<JsonArray>().add(1);
    par["encryption"].to<JsonArray>().add("aes_128_ccm");
    par["passcode_type"]="userpw";
    String payload;serializeJson(req,payload);
    JsonDocument result;
    if(!postJson(baseUrl_+"/",payload,result))return false;
    JsonVariant reg=result["result"];
    if(reg["cipher_suites"].as<int>()!=1 ||
       String(reg["encryption"].as<const char*>())!="aes_128_ccm"){
      error_="Negotiated TPAP suite unsupported";return false;
    }
    std::vector<uint8_t> dr,salt,R;
    if(!un64(reg["dev_random"].as<String>(),dr) ||
       !un64(reg["dev_salt"].as<String>(),salt) ||
       !un64(reg["dev_share"].as<String>(),R) ||
       dr.size()!=32 || (R.size()!=65 && R.size()!=33)){error_="Invalid TPAP register fields";return false;}
    int iterations=reg["iterations"].as<int>();
    if(iterations<=0||iterations>100000){error_="Invalid PBKDF2 iterations";return false;}
    // TPAP plug credentials are derived from the *Tapo account password*
    // according to the device's advertised extra_crypt transform.
    JsonVariant crypt=reg["extra_crypt"];
    if(crypt.isNull() || String(crypt["type"].as<const char*>())!="password_shadow"){
      error_="Unsupported TPAP extra_crypt type";return false;
    }
    int passwordId=crypt["params"]["passwd_id"].as<int>();
    String password;
    if(passwordId==2){
      uint8_t sh[20];
      if(!digest((const uint8_t*)pass_.c_str(),pass_.length(),sh,MBEDTLS_MD_SHA1)){
        error_="SHA1 credential failed";return false;
      }
      char text[41];for(int i=0;i<20;i++)sprintf(text+i*2,"%02x",sh[i]);
      password=text;
    } else if(passwordId==4) {
      password=pass_;
    } else {
      error_="Unsupported TPAP password_shadow id "+String(passwordId);return false;
    }
    uint8_t derived[80];
    int rc=mbedtls_pkcs5_pbkdf2_hmac_ext(MBEDTLS_MD_SHA256,
        (const uint8_t*)password.c_str(),password.length(),
        salt.data(),salt.size(),iterations,sizeof(derived),derived);
    if(rc){error_="PBKDF2 failed";return false;}
    mbedtls_ecp_group g;mbedtls_ecp_group_init(&g);
    mbedtls_ecp_point M,N,r,L,prime,Z,V;
    for(auto*p:{&M,&N,&r,&L,&prime,&Z,&V})mbedtls_ecp_point_init(p);
    mbedtls_mpi a,b,w0,w1,x,nw0,one;
    for(auto*p:{&a,&b,&w0,&w1,&x,&nw0,&one})mbedtls_mpi_init(p);
    std::vector<uint8_t> mb,nb;
    bool good=hexDecode("04886e2f97ace46e55ba9dd7242579f2993b64e16ef3dcab95afd497333d8fa12f5ff355163e43ce224e0b0e65ff02ac8e5c7be09419c785e0ca547d55a12e2d20",mb) &&
      hexDecode("04d8bbd6c639c62937b04d997f38c3770719c629d7014d49a24b4f98baa1292b4907d60aa6bfade45008a636337f5168c64d9bd36034808cd564490b1e656edbe7",nb);
    if(good)good=mbedtls_ecp_group_load(&g,MBEDTLS_ECP_DP_SECP256R1)==0 &&
      mbedtls_ecp_point_read_binary(&g,&M,mb.data(),mb.size())==0 &&
      mbedtls_ecp_point_read_binary(&g,&N,nb.data(),nb.size())==0 &&
      readP256Point(g,r,R) &&
      mbedtls_mpi_read_binary(&a,derived,40)==0 &&
      mbedtls_mpi_read_binary(&b,derived+40,40)==0 &&
      mbedtls_mpi_mod_mpi(&w0,&a,&g.N)==0 &&
      mbedtls_mpi_mod_mpi(&w1,&b,&g.N)==0 &&
      mbedtls_mpi_lset(&one,1)==0;
    uint8_t random[48];esp_fill_random(random,sizeof(random));
    if(good)good=mbedtls_mpi_read_binary(&x,random,sizeof(random))==0 &&
      mbedtls_mpi_mod_mpi(&x,&x,&g.N)==0 &&
      mbedtls_mpi_sub_mpi(&nw0,&g.N,&w0)==0 &&
      mbedtls_ecp_muladd(&g,&L,&x,&g.G,&w0,&M)==0 &&
      mbedtls_ecp_muladd(&g,&prime,&one,&r,&nw0,&N)==0 &&
      mbedtls_ecp_mul(&g,&Z,&x,&prime,rng,nullptr)==0 &&
      mbedtls_ecp_mul(&g,&V,&w1,&prime,rng,nullptr)==0;
    std::vector<uint8_t> lb(65),rb(65),zb(65),vb(65);
    size_t n=0;
    if(good)good=mbedtls_ecp_point_write_binary(&g,&L,MBEDTLS_ECP_PF_UNCOMPRESSED,&n,lb.data(),lb.size())==0 &&
      mbedtls_ecp_point_write_binary(&g,&r,MBEDTLS_ECP_PF_UNCOMPRESSED,&n,rb.data(),rb.size())==0 &&
      mbedtls_ecp_point_write_binary(&g,&Z,MBEDTLS_ECP_PF_UNCOMPRESSED,&n,zb.data(),zb.size())==0 &&
      mbedtls_ecp_point_write_binary(&g,&V,MBEDTLS_ECP_PF_UNCOMPRESSED,&n,vb.data(),vb.size())==0;
    uint8_t ch[32],th[32],userMac[32],expected[32],macKeys[64],shared[32];
    std::vector<uint8_t> context={'P','A','K','E',' ','V','1'};
    context.insert(context.end(),ur,ur+32);context.insert(context.end(),dr.begin(),dr.end());
    if(good)good=digest(context.data(),context.size(),ch);
    std::vector<uint8_t> transcript;
    if(good){
      addPiece(transcript,ch,32);
      addPiece(transcript,nullptr,0);addPiece(transcript,nullptr,0);
      addPiece(transcript,mb.data(),mb.size());addPiece(transcript,nb.data(),nb.size());
      addPiece(transcript,lb.data(),lb.size());addPiece(transcript,rb.data(),rb.size());
      addPiece(transcript,zb.data(),zb.size());addPiece(transcript,vb.data(),vb.size());
      // Match the verified Rust tapo client: w0 is exactly 32 bytes,
      // even when its most significant bytes happen to be zero.
      uint8_t wb[32]={0};
      if(mbedtls_mpi_write_binary(&w0,wb,sizeof(wb))!=0)good=false;
      if(good){
        addPiece(transcript,wb,sizeof(wb));
        good=digest(transcript.data(),transcript.size(),th);
      }
    }
    if(good)good=hkdfNoSalt(th,32,"ConfirmationKeys",macKeys,64) &&
       hkdfNoSalt(th,32,"SharedKey",shared,32) &&
       hmac(macKeys,32,rb.data(),rb.size(),userMac) &&
       hmac(macKeys+32,32,lb.data(),lb.size(),expected);
    for(auto*p:{&M,&N,&r,&L,&prime,&Z,&V})mbedtls_ecp_point_free(p);
    for(auto*p:{&a,&b,&w0,&w1,&x,&nw0,&one})mbedtls_mpi_free(p);
    mbedtls_ecp_group_free(&g);
    if(!good){error_="SPAKE2+ key exchange computation failed";return false;}
    req.clear();req["method"]="login";
    auto share=req["params"].to<JsonObject>();
    share["sub_method"]="pake_share";
    Serial.println("TPAP pake_share");
    share["user_share"]=b64(lb.data(),lb.size());
    share["user_confirm"]=b64(userMac,32);
    payload="";serializeJson(req,payload);result.clear();
    if(!postJson(baseUrl_+"/",payload,result))return false;
    std::vector<uint8_t> remoteConfirm;
    if(!un64(result["result"]["dev_confirm"].as<String>(),remoteConfirm) ||
       remoteConfirm.size()!=32){
      error_="Invalid TPAP device confirmation";return false;
    }
    uint8_t diff=0;for(int i=0;i<32;i++)diff|=remoteConfirm[i]^expected[i];
    if(diff){error_="TPAP device authentication failed";return false;}
    // ArduinoJson serializes a missing field as "null" with as<String>().
    const char* token=result["result"]["stok"].as<const char*>();
    JsonVariant start=result["result"]["start_seq"];
    if(!token || !*token || !strcmp(token,"null") || !start.is<int32_t>()){
      error_="Invalid TPAP stok or start_seq";return false;
    }
    stok_=token;
    // Preserve the signed counter's wire bits, including negative starts.
    seq_=static_cast<uint32_t>(start.as<int32_t>());
    Serial.println("TPAP device proof and session fields verified");
    if(!hkdf(shared,32,"tp-kdf-salt-aes128-key","tp-kdf-info-aes128-key",aesKey_,16) ||
       !hkdf(shared,32,"tp-kdf-salt-aes128-iv","tp-kdf-info-aes128-iv",nonce_,12)){
      error_="TPAP key derivation failed";return false;
    }
    ready_=true;return true;
  }
  // Never clear an existing timer to make room for our own.
  bool armShutdown(unsigned seconds) {
    Serial.println("TPAP DS add_countdown_rule OFF");
    JsonDocument cmd,out;
    cmd["method"]="add_countdown_rule";
    cmd["params"]["enable"]=true;
    cmd["params"]["delay"]=seconds;
    cmd["params"]["desired_states"]["on"]=false;
    String payload,answer;
    serializeJson(cmd,payload);
    if(!postEncrypted(payload,answer))return false;
    if(deserializeJson(out,answer) || !out["error_code"].is<int>() ||
       out["error_code"].as<int>()!=0 || !out["result"]["id"].is<const char*>() ||
       !*out["result"]["id"].as<const char*>()){
      error_="Shutdown timer unconfirmed";return false;
    }
    Serial.println("TPAP OFF timer acknowledged");
    return true;
  }
  bool readPower(bool &on,bool logRead=true) {
    if(logRead) Serial.println("TPAP DS get_device_info");
    String answer;
    if(!postEncrypted(R"({"method":"get_device_info"})",answer))return false;
    JsonDocument out;
    if(deserializeJson(out,answer) || !out["error_code"].is<int>() ||
       out["error_code"].as<int>()!=0 || !out["result"]["device_on"].is<bool>()){
      error_="Invalid power readback";return false;
    }
    on=out["result"]["device_on"].as<bool>();
    if(logRead) Serial.printf("TPAP relay reports %s\n",on?"ON":"OFF");
    return true;
  }
  bool setPower(bool on) {
    Serial.println("TPAP DS set_device_info");
    if(!ready_){error_="No session";return false;}
    JsonDocument cmd;
    cmd["method"]="set_device_info";
    cmd["params"]["device_on"]=on;
    String payload,answer;serializeJson(cmd,payload);
    if(!postEncrypted(payload,answer))return false;
    JsonDocument out;
    if(deserializeJson(out,answer)){error_="Invalid encrypted reply";return false;}
    if(!out["error_code"].is<int>() || out["error_code"].as<int>()!=0){error_="Device refused command";return false;}
    return true;
  }
  bool on(){return setPower(true);}
  bool off(){return setPower(false);}
};
