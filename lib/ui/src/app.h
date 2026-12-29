#pragma once
#include <map>
#include <string>

#include "canvas.h"
#include "fleet.h"
#include "model.h"

namespace ui {

enum class Screen : uint8_t { Boot, Setup, Connecting, Searching, Pairing, Live };

// O que a pessoa pediu na tela, para a rede cumprir.
enum class Request : uint8_t { None, AddComputer, SetupWifi, ForgetAll, Cancel, NextComputer };

// Tudo que a interface precisa saber do mundo. Quem preenche é a rede (ou o simulador).
struct View {
  Screen screen = Screen::Boot;
  std::string apSsid, apPass;      // Setup
  std::string wifi, note;          // Connecting / avisos
  std::string code, cert, pairName;  // Pairing
  bool canCancel = false, canSwitch = false;
  std::vector<core::Computer> computers;
  core::Snapshot snap;             // Live
  bool online = false;             // algum computador no ar
  int64_t now = 0;                 // no mesmo relógio das sessões, em ms
  std::string clock;               // "14:32"
};

class App {
 public:
  void render(Canvas &c, const View &v, uint32_t t);
  Request tap(int x, int y, const View &v, uint32_t t);
  void hold(const View &v, uint32_t t);  // dedo parado: abre o menu
  bool inDetail() const { return !detail_.empty(); }
  bool inMenu() const { return menu_; }

 private:
  void boot(Canvas &c, uint32_t t);
  void setup(Canvas &c, const View &v, uint32_t t);
  void waiting(Canvas &c, const View &v, uint32_t t);
  void pairing(Canvas &c, const View &v, uint32_t t);
  void grid(Canvas &c, const View &v, uint32_t t);
  void cell(Canvas &c, const View &v, const core::Session &s, int x, int y, int w, int h, int unit, uint32_t t);
  void detail(Canvas &c, const View &v, const core::Session &s, uint32_t t);
  void menu(Canvas &c, const View &v, uint32_t t);
  void footer(Canvas &c, const View &v, uint32_t t);
  int pages(const View &v) const;

  std::string detail_;                    // id da sessão aberta
  uint32_t detailAt_ = 0, pageAt_ = 0;
  int page_ = 0;
  bool menu_ = false, confirm_ = false;
  uint32_t menuAt_ = 0;
  std::map<std::string, uint32_t> born_;  // quando cada bichinho apareceu, para a entrada animada
  std::string qrText_;
  std::string qr_;                        // módulos do QR, linha a linha
  int qrSize_ = 0;
};

}  // namespace ui
