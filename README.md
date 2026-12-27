# God Hand Double Impact • Android

Cooperativo local em tela dividida para dois controles. Projeto de Morebs baseado no [God Hand Rearmed](https://github.com/God-Hand-Rearmed/God-Hand-Rearmed/tree/f480edd5108c9565f48e9f0b12d43ed54e38e38e). Esta edição experimental para Android tem um canal próprio, separado do PC.

**[Baixar o APK da Alpha 08](https://github.com/ReinaldoSM/God-Hand-Double-Impact-Android/releases/download/android-alpha08/Double-Impact-Android-alpha08.apk)**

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

A Alpha 08 usa a assinatura Double Impact no Android 13 ou superior e mantém a assinatura anterior no Android 11 e 12. A verificação manual consulta uma segunda fonte se a primeira não mostrar uma versão mais nova.

Se você usa a Alpha 04, 05 ou 06, instale primeiro a Alpha 07 pelo launcher. Reabra o aplicativo na Alpha 07, toque em **Verificar atualizações** e instale a Alpha 08. Se o canal ainda mostrar a 07, aguarde alguns minutos e tente de novo. Mantenha o aplicativo instalado para preservar a ISO e o progresso.

Nas versões 04 e 05, feche o app por completo, abra novamente e toque em **Atualizar**. Se o Android pedir permissão, volte ao launcher e toque em **Instalar**.

A partir da Alpha 06, o launcher verifica este canal ao abrir e ao voltar depois de um minuto. Em redes sem limite de dados, baixa automaticamente o APK disponível. Em redes limitadas, toque em **Atualizar** para baixar. O launcher confere tamanho, SHA-256, pacote, versão e assinatura. Toque em **Instalar** e confirme no Android. Se a consulta falhar, use **Verificar atualizações**. É possível jogar offline após importar a ISO.

## Desenvolvimento

A Alpha 08 ainda precisa de validação em aparelhos reais. Relate o modelo do celular, versão do Android, controles usados, renderizador e passos para reproduzir o problema. Não envie ISOs ou dados pessoais.

O código desta versão está na tag android-alpha08. Consulte [a base original e os créditos](README-Rearmed.md), [a licença GPL-3.0](LICENSE), [os arquivos alterados pela equipe Double Impact](DOUBLE-IMPACT-CHANGES.txt) e [as instruções de compilação](docs/BUILDING.md). As alterações adaptam a campanha cooperativa, controles, câmeras, dificuldade, modelos, vozes, menus, empacotamento e atualizações ao Android.

Para compilar, gere o código, módulos e VU com sua própria cópia americana seguindo o guia da base. Com JDK, SDK Android 35, NDK, CMake, Ninja e compilador host instalados, configure ANDROID_HOME e JAVA_HOME e execute python -I tools/android/build_apk.py all. O script descreve as opções de compilação. Builds locais usam sua própria chave. O arquivo tools/android/actors.patch contém instruções de reconstrução dos personagens a partir da ISO local. O APK e o código-fonte são distribuídos separadamente.
