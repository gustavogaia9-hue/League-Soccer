# Especificação Técnica: Fork do `League-Soccer` com Base FC 27 (Brasil + Mundo)

## 1. Visão Geral e Objetivo
Adaptar um fork do repositório `https://github.com/awest813/League-Soccer` (C++17, CMake, OpenGL, OpenAL, SQLite) para:
1. Injetar os dados de clubes e jogadores provenientes dos arquivos locais do usuário (`fc27_elencos_brasil.zip` e `fc27_elencos.zip`) usando a estrutura nativa de **Ligas Customizadas / SQLite** do jogo.
2. Compilar o executável Windows (`.exe`) **na nuvem via GitHub Actions**, preservando o espaço em disco do PC do usuário.
3. Garantir execução confortável em **TV (tela cheia)** utilizando **controle de PS4 (DualShock 4 via Steam Input / XInput)**.

---

## 2. Restrições do Ambiente Local
- **Sistema Operacional:** Windows
- **Memória RAM:** 8 GB (suficiente para rodar o jogo em OpenGL, evitar processos pesados em paralelo).
- **Espaço em disco disponível:** ~5 GB livres.
  - **Regra crítica:** Não exigir instalação local de compiladores pesados (como Visual Studio Build Tools ou toolchains C++ completos). Todo o build do `.exe` deve ocorrer no **GitHub Actions**.
  - **Entrega local:** O usuário apenas baixa o artefato `.zip` compilado (estimativa de 200 MB a 400 MB) e executa o jogo.

---

## 3. Arquivos de Dados de Entrada (Fornecidos pelo Usuário)
Os arquivos abaixo devem ser extraídos em uma pasta temporária `data/raw_fc27/` (adicionada ao `.gitignore` caso o usuário não queira versionar os `.zip` brutos, ou mantida via script de importação):

| Arquivo ZIP | Tamanho (compactado / total) | Conteúdo Interno | Finalidade |
| :--- | :--- | :--- | :--- |
| `fc27_elencos_brasil.zip` | ~4,8 MB / ~32,6 MB | `times_fc27.json` (~27,0 MB), `jogadores_fc27.csv` (~5,6 MB) | Base principal priorizando clubes e elencos brasileiros |
| `fc27_elencos.zip` | ~4,7 MB / ~30,0 MB | `times_fc27.json` (~25,0 MB), `jogadores_fc27.csv` (~5,0 MB) | Base complementar / global de clubes e jogadores |

### Estratégia de Inspeção e Importação (Python)
Como os arquivos são grandes (~62,6 MB descompactados no total), **não** carregue os arquivos inteiros no contexto da IA. Crie um script Python leve (`scripts/import_fc27.py`) que:
1. **Inspecione o schema:** Leia apenas as primeiras chaves de `times_fc27.json` e o cabeçalho + 5 primeiras linhas de `jogadores_fc27.csv` em ambos os arquivos.
2. **Deduplique e priorize:**
   - Compare os IDs/nomes entre `fc27_elencos_brasil.zip` e `fc27_elencos.zip`.
   - Em caso de conflito de clube ou jogador, **priorize os dados de `fc27_elencos_brasil.zip`** para clubes e atletas brasileiros.
3. **Mapeie para o `League-Soccer`:**
   - Identifique o schema SQLite ou o formato de Ligas Customizadas utilizado pelo `League-Soccer` no código-fonte.
   - Mapeie campos de **Clube**: Nome, Nome Curto/Sigla, Liga/Divisão, País, Cores primária/secundária, Estádio (nome e capacidade) e Reputação/Orçamento.
   - Mapeie campos de **Jogador**: Nome, Clube atual, Nacionalidade, Idade/Data de Nascimento, Posição principal/secundária, Overall/Atributos técnicos e físicos (normalizados para a escala do `League-Soccer`), Valor de mercado e Salário.
4. **Gere saída limpa:** Exporte um banco SQLite pronto (ou arquivos de liga customizada) em `assets/data/` ou `database/`, além de um relatório curto `scripts/import_report.txt` com:
   - Total de clubes importados (Brasil vs. Resto do Mundo).
   - Total de jogadores importados.
   - Campos ignorados ou preenchidos com valor padrão.

---

## 4. Estrutura do Futebol Brasileiro e Modo Carreira
Ao montar as ligas customizadas no jogo a partir dos dados importados:
- **Brasileirão Série A:** 20 clubes principais (pontos corridos, turno e returno, rebaixamento dos 4 últimos).
- **Brasileirão Série B (se presente nos dados):** 20 clubes (pontos corridos, acesso dos 4 primeiros).
- **Copas e Competições:** Estruturar mata-mata nacional (estilo Copa do Brasil) utilizando os clubes das divisões configuradas, além de ligas europeias/internacionais presentes em `fc27_elencos.zip` para o mercado de transferências e competições globais.
- **Modo Carreira:** Preservar compatibilidade total com os 3 modos existentes no `League-Soccer` (Dono/GM, Treinador e Jogador em desenvolvimento), mercado de transferências, finanças, contratos e upgrades de estádio.
- **Idioma:** Manter os menus em Português.

---

## 5. Experiência na TV e Controle de PS4 (DualShock 4)
O jogo será executado em tela cheia na TV com controle de PS4 (via **Steam Input** adicionando o `.exe` como "Jogo não-Steam" ou via **DS4Windows** em modo XInput).
- Garantir que o layout de botões padrão suporte **estilo FIFA/PES** em XInput.
- Manter navegação de menus 100% operável pelo **D-Pad / Analógico esquerdo**, `X/A` (confirmar) e `O/B` (voltar), sem depender de mouse ou teclado após abrir o jogo.
- Ao ajustar HUD ou menus, priorizar **fontes maiores e bom contraste** para leitura confortável a distância (sofá/TV).
- Manter suporte nativo a **tela cheia** na resolução da TV.

---

## 6. Pipeline de Build Automático (GitHub Actions)
Criar o arquivo `.github/workflows/build-windows.yml` com as seguintes especificações:
- **Trigger:** `push` na branch `main` (e `workflow_dispatch` manual).
- **Runner:** `windows-latest`.
- **Ferramentas no runner:** CMake, compilador C++17 (MSVC ou MinGW-w64) e dependências do `League-Soccer` (OpenGL, OpenAL, SQLite).
- **Etapas:**
  1. Checkout do repositório.
  2. Instalação/configuração das dependências via `vcpkg` ou `MSYS2` (o que for mais compatível com o `CMakeLists.txt` original do repositório).
  3. Configuração do CMake em modo `Release` e compilação.
  4. Empacotamento em uma pasta `dist/` contendo:
     - Executável `.exe`
     - Todas as `.dll` necessárias (OpenAL, SQLite, runtime C++, etc.)
     - Pasta de `assets/` e o banco de dados já populado com os times FC 27.
  5. Upload de `dist/` como Artifact (`LeagueSoccer-FC27-Windows.zip`).

---

## 7. Ordem de Execução Sugerida para o Antigravity
1. **Clonar/Inspecionar** o repositório `League-Soccer` (`CMakeLists.txt`, estrutura de pastas, schema SQLite/ligas customizadas).
2. **Criar `.github/workflows/build-windows.yml`** e validar um primeiro build limpo (sem alterações de dados) para garantir que a compilação na nuvem funciona.
3. **Executar o script de inspeção** em `fc27_elencos_brasil.zip` e `fc27_elencos.zip` e apresentar ao usuário o mapeamento de colunas encontrado antes de gravar o banco final.
4. **Implementar e rodar `scripts/import_fc27.py`** gerando o banco de dados/ligas customizadas com o Brasileirão + ligas globais.
5. **Ajustar padrões de UX** (idioma português, tela cheia, layout de controle FIFA/XInput) sem alterar desnecessariamente o motor gráfico.
6. **Commit e push** para disparar o build final no GitHub Actions e avisar o usuário quando o `.zip` estiver pronto para download.

---

## 8. Critérios de Aceitação
- [ ] Workflow do GitHub Actions conclui com sucesso e gera o `.zip` executável com todas as DLLs.
- [ ] Jogo abre no Windows (8 GB RAM) em tela cheia e reconhece o controle de PS4 via Steam/XInput.
- [ ] Clubes e jogadores de `fc27_elencos_brasil.zip` (prioritários) e `fc27_elencos.zip` aparecem corretamente no jogo com seus elencos.
- [ ] Modo Carreira permite iniciar uma temporada no Brasileirão, jogar partidas com controle e salvar/carregar o progresso sem crash.
