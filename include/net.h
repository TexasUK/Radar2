#pragma once
#include <stdint.h>
#include <vector>
#include "settings.h"

struct Network {
  char ssid[33];
  int rssi;
  bool open;
};

enum class TryState : uint8_t { Idle, Trying, Joined, WrongPassword, NoAnswer };

// Call these only from loop().
void netBegin();                               // joins the saved network
void netLoop();                                // keeps the connection going
bool netConnected();
uint32_t netDownMs();                          // how long there has been no Wi-Fi

void netScan();                                // pauses joining, to look around
bool netScanDone(std::vector<Network>& out);   // strongest first; true once per scan
void netTry(const WifiLogin& login);           // does not save it
TryState netTryState();
void netResume();                              // back to the saved network
