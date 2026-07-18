#pragma once

#include <functional>
#include <string>

namespace Modding {

using LogCallback = std::function<void(const std::string&)>;

// Renderiza o conjunto de ferramentas externas de modding para o PID informado.
// Todas as operacoes usam /proc/<pid>/mem no host; nenhuma API IL2CPP e chamada
// diretamente do processo do overlay.
void draw(int target_pid, const std::string& package_name, const LogCallback& log);

// Para a thread de freeze antes de destruir a janela/aplicacao.
void shutdown();

// Executa testes nao destrutivos contra a memoria do proprio processo.
bool self_test(std::string& report);

// Relatorio textual, somente leitura, do perfil Unity conhecido em um PID.
bool unity_runtime_report(int target_pid, std::string& report);

} // namespace Modding
