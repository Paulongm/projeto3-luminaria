# Projeto 3: Animação e técnicas de renderização

INF1761 Computação Gráfica, PUC-Rio. Uma luminária salta em um palco com objetos simples, em C++ e WebGPU (wgpu-native e GLFW), sobre o grafo de cena fornecido em aula.

## Como compilar e rodar

```
cd C++
make
./projeto3
```

Medida de desempenho (sem janela, fora de tela): `./projeto3 --bench`.

Requer GLFW (`brew install glfw`) e os headers e a biblioteca do wgpu-native em `/opt/homebrew/include` e `/opt/homebrew/lib`.

## O que foi implementado

- Cena base: chão, cubos, esferas e uma cerca, iluminados por duas luzes pontuais (a do ambiente e a da lâmpada da luminária, em cone).
- Fidelidade: amostragem múltipla (MSAA 4x), ligada e desligada em tempo de execução.
- Luminária com dois novos movimentos: salto na direção do olhar com pirueta e salto mortal.
- Shadow mapping com filtro PCF, com um mapa de sombra para cada luz.

## Controles

| Tecla | Ação |
| --- | --- |
| seta para baixo / cima | abaixar / levantar |
| seta para a direita / esquerda | pular para a frente / para trás (com a luminária abaixada) |
| A / D | virar a cabeça |
| G | salto na direção do olhar, com pirueta |
| S | salto mortal |
| R | voltar à posição inicial |
| M | MSAA 4x ligado / desligado |
| H | sombras ligadas / desligadas |
| P | filtro: sombra dura, PCF 3x3, 5x5, 7x7 |
| I | bias do mapa de sombra ligado / desligado |
| T | resolução do mapa de sombra: 2048 / 512 |
| L | lâmpada acesa / apagada |
| arrastar com o mouse | arcball |
| roda do mouse | aproximar / afastar |
| V | lupa: amplia 8 vezes os pixels sob o mouse (para ver o efeito do MSAA) |
| Q | sair |

O estado atual das opções aparece no título da janela.

## Arquivos do projeto

- `C++/main_projeto3.cpp`: cena, passadas de renderização, interação e medida de desempenho.
- `C++/luxor/`: código da luminária do curso, estendido (`luxor.cpp`, `luxorengine.*` e `animation.*`).
- `C++/spotlight.h`, `C++/spotlight.cpp`: luz em cone, usada pela lâmpada.
- `C++/lens.h`, `C++/lens.cpp`, `shaders/projeto3/lens.wgsl`: lupa para inspecionar os pixels.
- `shaders/projeto3/scene.wgsl`: iluminação por fragmento e sombras com PCF.
- `shaders/projeto3/shadow.wgsl`: passada de profundidade do mapa de sombra.

O restante de `C++/` e as malhas em `meshes/` são o código base fornecido pelo professor.
