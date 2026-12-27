# God Hand Double Impact • Android

Cooperativo local em tela dividida para dois controles. Projeto de Morebs baseado no [God Hand Rearmed](https://github.com/God-Hand-Rearmed/God-Hand-Rearmed/tree/f480edd5108c9565f48e9f0b12d43ed54e38e38e). Esta edição experimental para Android tem um canal próprio, separado do PC.

**[Baixar o APK da Alpha 04](https://github.com/ReinaldoSM/God-Hand-Double-Impact-Android/releases/download/android-alpha04/Double-Impact-Android-alpha04.apk)**

## Como jogar

1. Use um aparelho ARM64 com Android 11 ou superior. Instale o APK. Se já usa a Alpha 03, atualize por cima para manter os dados.
2. Importe sua própria ISO americana de God Hand (SLUS-21503). A ISO não acompanha o projeto.
3. Conecte dois controles Bluetooth ou USB OTG, teste os botões e inicie o co-op.
4. Ao chegar ao menu principal, escolha os personagens. Para reabrir o seletor nesse menu, pressione Y ou Triângulo.

| Controle | Função |
| --- | --- |
| Esquerda e direita ou LB e RB | Trocar personagem |
| Cima e baixo | Trocar traje |
| A ou X do PlayStation | Salvar escolha individual |
| Start | Salvar os dois e voltar |
| B ou Círculo | Voltar |

## Atualizações

A partir da Alpha 04, o launcher consulta latest.json neste repositório ao abrir. Quando houver uma versão nova, confira as novidades e toque em Atualizar. O launcher verifica tamanho, SHA-256, pacote, versão e assinatura. O Android pede a confirmação da instalação. É possível jogar sem internet depois de importar a ISO.

## Desenvolvimento

A Alpha 04 ainda precisa de validação em aparelhos reais. Relate o modelo do celular, versão do Android, controles usados, renderizador e passos para reproduzir o problema. Não envie ISOs ou dados pessoais.

O código desta versão está na tag android-alpha04. Consulte [a base original e os créditos](README-Rearmed.md), [a licença GPL-3.0](LICENSE), [os arquivos alterados pela equipe Double Impact](DOUBLE-IMPACT-CHANGES.txt) e [as instruções de compilação](docs/BUILDING.md). As alterações adaptam a campanha cooperativa, controles, câmeras, dificuldade, modelos, vozes, menus, empacotamento e atualizações ao Android.

Para compilar, gere o código, módulos e VU com sua própria cópia americana seguindo o guia da base. Com JDK, SDK Android 35, NDK, CMake, Ninja e compilador host instalados, configure ANDROID_HOME e JAVA_HOME e execute python -I tools/android/build_apk.py all. O script descreve as opções de compilação. Builds locais usam sua própria chave. O arquivo tools/android/actors.patch contém instruções de reconstrução dos personagens a partir da ISO local. O APK e o código-fonte são distribuídos separadamente.
