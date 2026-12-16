// Single-browser project variant. See SIMPLIFICATION_NOTES.txt.
// Keeps the V21 UART protocol and current Day2Page UI; no Cookie ownership.

#include <Arduino.h>
#include <ESP8266WiFi.h>
#include <ESP8266WebServer.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "Day1Hotspot.h"
#include "Day2Page.h"

enum class Phase {
  Idle,
  WaitDecision,
  WaitChallenge,
  WaitDenial,
  Challenge,
  WaitResult,
  Countdown,
  Recording,
  Checking,
  Result,
  Denied,
  TimedOut,
  LinkLost,
  Relocking,
};

static ESP8266WebServer server(80);
static bool serverStarted;
static Phase phase = Phase::Idle;
static unsigned long requestId;
static const char* challengeBand;
static unsigned long minX10, maxX10, rmsX10;
static long liveRmsX10 = -1;
static bool passed;
static unsigned long boardSeenAt, reconnectAt;
static bool boardSeen;
static char servoPhase[12] = "OFF";

static char uartLine[160];
static size_t uartLength;
static bool discardLine;

static bool parseNumber(const char* text, unsigned long& number)
{
  if (text == nullptr || *text < '0' || *text > '9') {
    return false;
  }
  char* end = nullptr;
  errno = 0;
  number = strtoul(text, &end, 10);
  return *end == '\0' && errno != ERANGE;
}

static const char* phaseName()
{
  switch (phase) {
    case Phase::Idle:          return "idle";
    case Phase::WaitDecision:  return "wait_decision";
    case Phase::WaitChallenge: return "wait_challenge";
    case Phase::WaitDenial:    return "wait_denial";
    case Phase::Challenge:     return "challenge";
    case Phase::WaitResult:    return "wait_result";
    case Phase::Countdown:     return "countdown";
    case Phase::Recording:     return "recording";
    case Phase::Checking:      return "checking";
    case Phase::Result:        return "result";
    case Phase::Denied:        return "denied";
    case Phase::TimedOut:      return "timeout";
    case Phase::LinkLost:      return "link_lost";
    case Phase::Relocking:     return "relocking";
  }
  return "idle";
}

static void sendJson(int code, const char* body)
{
  server.sendHeader("Cache-Control", "no-store");
  server.send(code, "application/json; charset=utf-8", body);
}

static void sendState()
{
  char id[24] = "null";
  if (requestId != 0) {
    snprintf(id, sizeof(id), "%lu", requestId);
  }
  const bool hasChallenge = phase == Phase::Challenge || phase == Phase::WaitResult ||
    phase == Phase::Countdown || phase == Phase::Recording || phase == Phase::Checking || phase == Phase::Result;
  char challenge[88] = "null";
  if (hasChallenge && challengeBand != nullptr) {
    snprintf(challenge, sizeof(challenge), "{\"band\":\"%s\",\"min_x10\":%lu,\"max_x10\":%lu}",
             challengeBand, minX10, maxX10);
  }
  char result[100] = "null";
  if (phase == Phase::Result) {
    snprintf(result, sizeof(result),
             "{\"verdict\":\"%s\",\"rms_x10\":%lu}", passed ? "PASS" : "FAIL", rmsX10);
  }
  const bool boardOnline = boardSeen && millis() - boardSeenAt < 4500UL;
  char body[512];
  snprintf(body, sizeof(body),
           "{\"request_id\":%s,\"phase\":\"%s\","
           "\"challenge\":%s,\"result\":%s,"
           "\"live_rms_x10\":%ld,\"servo\":\"%s\"}",
           id, boardOnline ? phaseName() : "board_offline",
           challenge, result, liveRmsX10,
           boardOnline ? servoPhase : "UNKNOWN");
  sendJson(200, body);
}

static void reportLive() {
  Serial.printf("LIVE %lu\n", requestId);
}
static void pollState() {
  reportLive();
  sendState();
}
static void reportIP() {
  Serial.print("FW V21\n");
  if (WiFi.status() == WL_CONNECTED) Serial.printf("IP %s\n", WiFi.localIP().toString().c_str());
  else Serial.print("IP 0.0.0.0\n");
}

static bool validateRequestId()
{
  if (!boardSeen || millis() - boardSeenAt >= 4500UL) {
    sendJson(503,"{\"error\":\"board_offline\"}"); return false;
  }
  const String idText = server.arg("request_id");
  unsigned long id;
  if (!parseNumber(idText.c_str(), id) || id == 0) {
    sendJson(400, "{\"error\":\"invalid_request_id\"}");
    return false;
  }
  if (id != requestId) {
    sendJson(409, "{\"error\":\"request_changed\"}");
    return false;
  }
  return true;
}

static void acceptDecision()
{
  if (!validateRequestId()) {
    return;
  }
  const String decision = server.arg("decision");
  if (decision != "APPROVE" && decision != "DENY") {
    sendJson(400, "{\"error\":\"invalid_decision\"}");
    return;
  }
  if (phase != Phase::WaitDecision) {
    sendJson(409, "{\"error\":\"decision_already_closed\"}");
    return;
  }
  phase = decision == "APPROVE" ? Phase::WaitChallenge : Phase::WaitDenial;
  reportLive();
  Serial.printf("DECISION %lu %s\n", requestId, decision.c_str());
  sendState();
}

static void acceptReady()
{
  if (!validateRequestId()) {
    return;
  }
  if (phase != Phase::Challenge) {
    sendJson(409, "{\"error\":\"challenge_not_ready\"}");
    return;
  }
  phase = Phase::WaitResult;
  reportLive();
  Serial.printf("READY %lu\n", requestId);
  sendState();
}

static const char* parseChallengeBand(const char* value)
{
  if (strcmp(value, "LOW") == 0) return "LOW";
  if (strcmp(value, "MID") == 0) return "MID";
  if (strcmp(value, "HIGH") == 0) return "HIGH";
  return nullptr;
}

static void handleState(const char* value)
{
  if (phase == Phase::WaitResult && strcmp(value, "COUNTDOWN") == 0) {
    phase = Phase::Countdown; return;
  }
  if ((phase == Phase::WaitResult || phase == Phase::Countdown) && strcmp(value, "RECORDING") == 0) {
    phase = Phase::Recording; return;
  }
  if ((phase == Phase::WaitResult || phase == Phase::Countdown || phase == Phase::Recording)
      && strcmp(value, "CHECKING") == 0) {
    phase = Phase::Checking; return;
  }
  if (phase == Phase::WaitDenial && strcmp(value, "DENIED") == 0) {
    phase = Phase::Denied;
    return;
  }

  const bool requestActive = phase == Phase::WaitDecision || phase == Phase::WaitChallenge ||
                             phase == Phase::WaitDenial || phase == Phase::Challenge ||
                             phase == Phase::WaitResult || phase == Phase::Countdown ||
                             phase == Phase::Recording || phase == Phase::Checking;
  if (requestActive && strcmp(value, "TIMEOUT") == 0) {
    phase = Phase::TimedOut;
  } else if (requestActive && strcmp(value, "LINK_LOST") == 0) {
    phase = Phase::LinkLost;
  }
}

// Idempotent display snapshot from TM4C. Never authorizes a new attempt.
static void handleSnapshot(char* line)
{
  char* rest=nullptr;
  strtok_r(line," ",&rest);
  const char* f[9];
  for(unsigned i=0;i<9;++i) { f[i]=strtok_r(nullptr," ",&rest); if(!f[i])return; }
  if(strtok_r(nullptr," ",&rest))return;
  unsigned long id,low,high,rms,live,raw;
  if(!parseNumber(f[0],id)||!parseNumber(f[3],low)||!parseNumber(f[4],high)||
     !parseNumber(f[5],rms)||!parseNumber(f[6],live)||!parseNumber(f[7],raw)||
     id<requestId||low>=high||high>40950||rms>40950||live>40950||raw>40950)return;
  const char* band=parseChallengeBand(f[2]); if(!band)return;
  Phase next;
  if(!strcmp(f[1],"idle"))next=Phase::Idle;
  else if(!strcmp(f[1],"wait_decision"))next=Phase::WaitDecision;
  else if(!strcmp(f[1],"challenge"))next=Phase::Challenge;
  else if(!strcmp(f[1],"countdown"))next=Phase::Countdown;
  else if(!strcmp(f[1],"recording"))next=Phase::Recording;
  else if(!strcmp(f[1],"checking"))next=Phase::Checking;
  else if(!strcmp(f[1],"pass")||!strcmp(f[1],"fail"))next=Phase::Result;
  else if(!strcmp(f[1],"denied"))next=Phase::Denied;
  else if(!strcmp(f[1],"timeout"))next=Phase::TimedOut;
  else if(!strcmp(f[1],"link_lost"))next=Phase::LinkLost;
  else if(!strcmp(f[1],"relocking"))next=Phase::Relocking;
  else return;
  if(strcmp(f[8],"OFF")&&strcmp(f[8],"LOCK")&&strcmp(f[8],"OPENING")&&
     strcmp(f[8],"HOLD")&&strcmp(f[8],"RETURNING")&&strcmp(f[8],"MANUAL"))return;
  requestId=id;phase=next;challengeBand=band;minX10=low;maxX10=high;
  rmsX10=rms;liveRmsX10=live;passed=!strcmp(f[1],"pass");
  snprintf(servoPhase,sizeof(servoPhase),"%s",f[8]);
  boardSeen=true;boardSeenAt=millis();
}
static void handleLine(char* line)
{
  if(!strncmp(line,"SNAP ",5)) { handleSnapshot(line); return; }
  if (strcmp(line, "GETIP") == 0) { boardSeen=true;boardSeenAt=millis();reportIP(); return; }
  if (strcmp(line, "BOOT") == 0) {
    requestId = 0; phase = Phase::Idle; challengeBand = nullptr; liveRmsX10 = -1;
    passed = false;
    snprintf(servoPhase,sizeof(servoPhase),"OFF");boardSeen=false;
    return;
  }
  char* rest = nullptr;
  const char* type = strtok_r(line, " ", &rest);
  if (type == nullptr) {
    return;
  }
  unsigned long id;
  if (!parseNumber(strtok_r(nullptr, " ", &rest), id) || id == 0) {
    return;
  }
  const char* value = strtok_r(nullptr, " ", &rest);
  if (strcmp(type, "REQUEST") == 0 && value == nullptr && id > requestId) {
    requestId = id;
    liveRmsX10 = -1;
    challengeBand = nullptr;
    phase = Phase::WaitDecision;
    return;
  }
  if (id != requestId || value == nullptr) {
    return;
  }
  if (!strcmp(type, "RMS")) {
    unsigned long rms;
    if (parseNumber(value, rms) && rms <= 40950UL && !strtok_r(nullptr, " ", &rest))
      liveRmsX10 = (long)rms;
    return;
  }
  if (phase == Phase::WaitChallenge && strcmp(type, "CHALLENGE") == 0) {
    const char* band = parseChallengeBand(value);
    unsigned long low, high;
    if (band && parseNumber(strtok_r(nullptr, " ", &rest), low) &&
        parseNumber(strtok_r(nullptr, " ", &rest), high) && low < high &&
        strtok_r(nullptr, " ", &rest) == nullptr) {
      minX10 = low; maxX10 = high;
      challengeBand = band;
      phase = Phase::Challenge;
    }
  } else if (strcmp(type, "STATE") == 0 && strtok_r(nullptr, " ", &rest) == nullptr) {
    handleState(value);
  } else if ((phase == Phase::WaitResult || phase == Phase::Countdown ||
              phase == Phase::Recording || phase == Phase::Checking) && strcmp(type, "RESULT") == 0) {
    unsigned long measured;
    if ((strcmp(value, "PASS") == 0 || strcmp(value, "FAIL") == 0) &&
        parseNumber(strtok_r(nullptr, " ", &rest), measured) &&
        strtok_r(nullptr, " ", &rest) == nullptr) {
      passed = strcmp(value, "PASS") == 0;
      rmsX10 = measured;
      phase = Phase::Result;
    }
  }
}

static void readUart()
{
  unsigned budget=256;
  while (budget-- && Serial.available() > 0) {
    const int byte = Serial.read();
    if (byte == '\n') {
      if (uartLength != 0 && uartLine[uartLength - 1] == '\r') {
        --uartLength;
      }
      if (!discardLine && uartLength != 0) {
        uartLine[uartLength] = '\0';
        handleLine(uartLine);
      }
      uartLength = 0;
      discardLine = false;
    } else if (!discardLine && uartLength + 1 < sizeof(uartLine) &&
               ((byte >= ' ' && byte <= '~') || byte == '\r')) {
      uartLine[uartLength++] = static_cast<char>(byte);
    } else {
      discardLine = true;
    }
  }
}

static void servePage()
{
  server.sendHeader("Cache-Control", "no-store");
  server.send_P(200, PAGE_CONTENT_TYPE, DAY2_PAGE);
}

void setup()
{
  Serial.setRxBufferSize(512);
  Serial.begin(115200, SERIAL_8N1);
  Serial.setDebugOutput(false);
  Serial.print("\nLEFT\n");
  WiFi.persistent(false);
  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  WiFi.begin(DAY1_SSID, DAY1_PASSWORD);
  server.on("/", HTTP_GET, servePage);
  server.on("/api/state", HTTP_GET, pollState);
  server.on("/api/decision", HTTP_POST, acceptDecision);
  server.on("/api/ready", HTTP_POST, acceptReady);
}

void loop()
{
  readUart();
  if (!serverStarted && WiFi.status() == WL_CONNECTED) {
    server.begin();
    serverStarted = true;
    reportIP();
  } else if (serverStarted && WiFi.status() != WL_CONNECTED) {
    server.stop(); serverStarted = false;
    Serial.print("IP 0.0.0.0\n");
  }
  if (serverStarted) {
    server.handleClient();
  }
  if(WiFi.status()!=WL_CONNECTED && millis()-reconnectAt>=15000UL) {
    reconnectAt=millis();WiFi.reconnect();
  }
  yield();
}
