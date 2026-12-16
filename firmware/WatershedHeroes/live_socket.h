#pragma once
#include <esp_http_server.h>
#include <atomic>

// Keep the IDF server task away from Arduino WebServer and mutable game state.
namespace Live {
static httpd_handle_t host=nullptr;
static QueueHandle_t inbox=nullptr;
struct Message { char query[160]; };
static std::atomic<bool> sending{false}, refresh{false};
static char payload[320];
static std::atomic<unsigned> clients{0};
static constexpr int slots=4;

static esp_err_t receive(httpd_req_t *req) {
  if(req->method==HTTP_GET){
    char origin[64]={};
    if(httpd_req_get_hdr_value_str(req,"Origin",origin,sizeof(origin))!=ESP_OK ||
       strcmp(origin,"http://192.168.4.1")!=0) return ESP_FAIL;
    refresh=true;
    Serial.println("WS client joined");
    return ESP_OK;
  }
  httpd_ws_frame_t frame={};
  if(httpd_ws_recv_frame(req,&frame,0)!=ESP_OK || frame.type!=HTTPD_WS_TYPE_TEXT ||
     frame.len==0 || frame.len>=sizeof(Message))return ESP_FAIL;
  Message msg={};
  frame.payload=reinterpret_cast<uint8_t*>(msg.query);
  if(httpd_ws_recv_frame(req,&frame,sizeof(msg.query)-1)!=ESP_OK)return ESP_FAIL;
  return xQueueSend(inbox,&msg,0)==pdTRUE ? ESP_OK : ESP_FAIL;
}

static void broadcast(void*) {
  int fds[slots];
  size_t count=slots;
  httpd_ws_frame_t frame={};
  frame.type=HTTPD_WS_TYPE_TEXT;
  frame.payload=reinterpret_cast<uint8_t*>(payload);
  frame.len=strlen(payload);
  if(httpd_get_client_list(host,&count,fds)==ESP_OK){
    unsigned connected=0;
    for(size_t i=0;i<count;i++){
      if(httpd_ws_get_fd_info(host,fds[i])!=HTTPD_WS_CLIENT_WEBSOCKET)continue;
      if(httpd_ws_send_frame_async(host,fds[i],&frame)!=ESP_OK)
        httpd_sess_trigger_close(host,fds[i]);
      else connected++;
    }
    clients=connected;
  }
  sending=false;
}

static bool begin(){
  inbox=xQueueCreate(8,sizeof(Message));
  if(!inbox)return false;
  httpd_config_t cfg=HTTPD_DEFAULT_CONFIG();
  cfg.server_port=81;
  cfg.max_open_sockets=slots;
  cfg.lru_purge_enable=true;
  cfg.send_wait_timeout=1;
  cfg.recv_wait_timeout=2;
  cfg.stack_size=6144;
  if(httpd_start(&host,&cfg)!=ESP_OK){host=nullptr;return false;}
  httpd_uri_t uri={};
  uri.uri="/live";
  uri.method=HTTP_GET;
  uri.handler=receive;
  uri.is_websocket=true;
  if(httpd_register_uri_handler(host,&uri)!=ESP_OK){
    httpd_stop(host);host=nullptr;return false;
  }
  return true;
}

// Never queue stale broadcasts behind a slow tablet.
static void publish(const String &state){
  static unsigned long last=0;
  if(!host || sending || state.length()>=sizeof(payload))return;
  if(!refresh.exchange(false) && state==payload && millis()-last<2500)return;
  state.toCharArray(payload,sizeof(payload));
  sending=true;
  if(httpd_queue_work(host,broadcast,nullptr)!=ESP_OK){
    sending=false;
    refresh=true;
  }else last=millis();
}
}
