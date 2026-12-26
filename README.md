# ARS1 — AI Resolution 1 (Etapa 1)

Esta entrega implementa apenas a primeira etapa do projeto:

- enumeração e seleção de janelas visíveis;
- captura da janela selecionada com Windows.Graphics.Capture;
- apresentação sem bordas no monitor associado à janela;
- apresentação Direct3D 11 com shader de escala bilinear;
- fila de captura com um único slot substituível (quadros antigos são descartados);
- hotkey global `Ctrl+Alt+F9` para parar a captura;
- opção `--selftest` para compilar os dois entry points do shader presente (`VSMain` e `PSMain`).

FSR 1, SMAA, Dear ImGui, overlay de métricas e modo IA ainda não fazem parte desta etapa.

## Requisitos

- Windows 10 x64, build 18362 (1903) ou posterior;
- Visual Studio 2022 com MSVC e Windows 10/11 SDK;
- CMake 3.24 ou posterior.

A criação de um item de captura para HWND exige Windows 10 1903 ou posterior. A propriedade de captura do cursor, introduzida no Windows 10 2004, é consultada em runtime antes de ser usada.

## Build local

Em um Developer PowerShell para Visual Studio:

```powershell
cmake -S . -B build -A x64 -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release --parallel
.\build\Release\ARS1.exe --selftest
```

O shader `src/present.hlsl` é convertido pelo CMake em um header C++ gerado e incorporado ao executável. Não há arquivo de shader externo necessário em runtime.

## Controles

- `Ctrl+Alt+F9`: encerra a captura e retorna ao painel.
- A janela de saída é `WS_EX_NOACTIVATE`, para não roubar o foco do jogo.

Nesta primeira etapa, o cursor do sistema permanece visível sobre a imagem em tela cheia. Ainda não existe remapeamento de coordenadas de mouse nem encaminhamento de cliques do monitor de saída para a janela original.
