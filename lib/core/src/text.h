#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace core {
// Lê um code point e avança `i`. Bytes inválidos ou cortados devolvem 0.
uint32_t nextCodepoint(const std::string &s, size_t &i);
size_t length(const std::string &s);
// Uma linha só, com espaços simples e sem o que a fonte não tem (emoji, controle, UTF-8 quebrado).
std::string clean(const std::string &s);
// Corta em `cols` colunas, com reticências.
std::string fit(const std::string &s, int cols);
// Quebra em até `maxLines` linhas; a última leva reticências se sobrar texto.
std::vector<std::string> wrap(const std::string &s, int cols, int maxLines);
std::string ago(int64_t ms);
}  // namespace core
