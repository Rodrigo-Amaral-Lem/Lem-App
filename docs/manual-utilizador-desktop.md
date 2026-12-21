# Manual de utilização da app Lem para desktop

Desktop · Versão 0.22.0 · Edição 2.44 · 21 de dezembro de 2026

Versão de leitura e impressão: [manual-utilizador-desktop.pdf](manual-utilizador-desktop.pdf).

Este ficheiro é a fonte editável do conteúdo. O PDF é gerado com o modelo Typst e inclui as ilustrações da interface. Consulte [Editar e gerar os manuais](manuals/README.md).

Registar intervenções de manutenção, reunir evidências e entregar relatórios completos.

**Para utilizadores finais**

Técnicos que utilizam a app no computador.

## 01 Como consultar este manual

Este manual acompanha a utilização da app Lem, desde a entrada na conta até à entrega de um relatório. Pode seguir o guia rápido ou consultar diretamente a tarefa de que precisa.

### Âmbito e convenções

Na interface, o relatório de intervenção é designado por **report**. Neste manual, as expressões a negrito identificam botões, opções ou estados da app. As ações são realizadas com o rato e o teclado. Clique nos botões e utilize a roda do rato ou a barra de deslocação para percorrer o relatório.

Esta edição descreve a versão integrada da app e o formulário de manutenção v11. Relatórios antigos ou fechados podem apresentar perguntas diferentes. As capturas utilizam dados fictícios. A disposição varia com o tamanho do ecrã e o sistema operativo. Todas as capturas desta edição mostram a interface desktop.

Este documento explica a aplicação. Os ensaios elétricos e os procedimentos de segurança seguem as instruções técnicas da Lem e devem ser realizados por pessoal qualificado.

### Consultar as notas do contrato

Ao criar um rascunho, o técnico ou administrador vê as **Notas** do PCVE ou da intervenção se houver texto. Com as notas vazias, abre diretamente o formulário. O técnico volta a ver as instruções ao reabrir o report. Escolha **Voltar ao report** para continuar ou consulte as notas no menu do report. A última leitura fica disponível sem rede, mesmo depois de o ID sair do contrato.

O administrador pode abrir o ícone de notas junto à seta do cartão, escolher **Editar notas** e **Guardar**. Para apagar as notas, guarde o campo vazio. No Excel, uma célula **Notas** vazia também apaga a nota do ID. Omitir a coluna conserva o texto. Se a pré-visualização indicar uma fórmula por calcular, recalcule a folha e guarde o ficheiro antes de importar. Se uma célula apresentar um erro do Excel, como **#REF!**, corrija a célula indicada. O lote só é guardado quando todos os erros estiverem resolvidos.

## 02 Começar a utilizar a app

### Preparar o dispositivo

Instale a app, reserve espaço para fotografias e vídeos e ligue o computador à Internet para obter os contratos e carregadores atribuídos.

1. Abra a app e clique no **ícone da conta**, no canto superior direito.

2. Em **Conta e ligação**, confirme o endereço em **Ligação ao servidor**. Para o alterar, abra essa secção, escreva o endereço e volte ao botão de entrada. **Usar servidor Lem** seleciona o piloto. Para desenvolvimento, indique **https://app-dev.loadingelectricmobility.com:4443**. Em legacy, indique o servidor da sua instalação.

3. Na edição Entra, escolha **Entrar com Microsoft**, conclua a autenticação no navegador e regresse à app. Na edição legacy, preencha **Email** e **Password** e escolha **Entrar**.

4. Para uma visita atribuída, abra **Ordens de trabalho**. Para trabalhar por contrato, abra **Contratos**, selecione o contrato e escolha **Atualizar**.

Num equipamento partilhado, para mudar de utilizador, termine a sessão na LEM e escolha **Entrar com outra conta**. Indique o **Email da conta LEM** e escolha **Continuar com esta conta**. Conclua a autenticação dessa conta na Microsoft e confirme o perfil ao regressar à LEM. **Usar entrada habitual** volta à entrada com a sessão Microsoft do navegador. Se o servidor indicar que ainda não suporta a escolha de conta, contacte a administração.

Ao reabrir a app, o servidor confirma a sessão. Sem rede, pode trabalhar com os dados locais. A sessão dura até oito horas em Entra e até 365 dias em legacy, salvo revogação. Num computador partilhado, escolha **Terminar sessão** quando acabar. Se a operação falhar, a conta continua aberta. Siga a mensagem junto ao botão e volte a tentar antes de entregar o computador.

Na edição Entra, o administrador abre **Gestão → Contas e acessos**, introduz o email e escolhe **Criar técnico**. O acesso aos contratos é atribuído separadamente.

### Abrir um perfil de teste no Windows

Numa compilação que inclua a opção **--data-dir**, abra o PowerShell na pasta do executável e execute **.\Lem.exe --data-dir "D:\LEM Testes\Revisão"**. Escolha uma pasta local onde possa escrever, fora da pasta de dados habitual. A versão publicada com a etiqueta v0.18.0 é anterior a esta opção.

Uma pasta nova começa com sessão terminada e sem reports. Repita o comando para reabrir os dados e as definições desse perfil. Pode manter o perfil habitual aberto ao mesmo tempo. A entrada com Microsoft usa o navegador do sistema.

### Encontrar uma tarefa

Depois de entrar, use os botões no topo da janela. Escolha **Ordens de trabalho** para ver as visitas atribuídas, **Corretivas** para uma reparação ou **Comissionamentos** para a entrada em serviço de um posto. Numa janela mais estreita, procure **OTs** ou abra **Menu** para ver os atalhos.

Para procurar um posto pela morada ou pelo ID, abra **PCVEs**. Se souber o nome do cliente ou do contrato, comece em **Contratos**. Dentro de um report, use **Opções** para as ações desse relatório. Se a janela for estreita, volte ao ecrã anterior para abrir **Menu**.

Só os administradores veem **Gestão**. Escolha **Contratos de preventivas** ou **Contratos de corretivas** para gerir os respetivos IDs. Em **Importação e reports**, confirme o contrato de preventivas no topo antes de importar uma folha ou alterar os logótipos. Em **Contas e acessos**, confirme o contrato antes de atribuir técnicos. Para mudar de área, escolha **Áreas de gestão**. Em **Contratos de corretivas**, use **Voltar**.

![Áreas de gestão e atalhos de um administrador numa janela larga. Dados fictícios.](manuals/images/gestao-desktop.png)

### Consultar documentos e atualizações

Em **Conta e ligação → Termos e privacidade**, escolha **Ver Termos de Utilização** ou **Ver Aviso de Privacidade**. Os dois PDFs incluem português e inglês e podem ser abertos antes do início de sessão ou sem rede, com o leitor de PDF do dispositivo. Quando a app inclui uma revisão, **Novos documentos legais · Consultar** mostra o resumo. **Marcar aviso como visto** dispensa o aviso dessa revisão.

A app procura novas versões no GitHub ao arrancar e a cada seis horas enquanto estiver aberta. O canal **Releases** apresenta versões estáveis. Nos ensaios de desenvolvimento, a opção **Incluir pré-releases** do menu de diagnóstico acrescenta versões de teste à pesquisa. A app escolhe a versão mais recente adequada ao dispositivo e ao método de autenticação.

Para verificar no momento, abra **Conta e ligação → Atualizações → Procurar atualizações**. A pesquisa funciona também com os lembretes semanais desligados. O aviso mostra a versão instalada, a disponível e as alterações. **Descarregar** abre o ficheiro no navegador. Conclua a instalação no dispositivo. Para rever o aviso, abra **Atualizações → Ver atualização**. Se desligar **Lembretes semanais**, continua a receber o primeiro aviso de cada nova versão. Quando o servidor exige uma versão superior, o aviso indica o mínimo necessário para voltar a entrar.

### Alterar a minha password (legacy)

Com sessão iniciada e ligação ao servidor, abra o **ícone da conta → Alterar a minha password**. Introduza a atual, repita a nova (12 a 200 caracteres) e escolha **Guardar password**. A sessão mantém-se neste dispositivo. Nos restantes, entre com a nova password.

### Repor a password de um técnico (administrador legacy)

Com ligação ao servidor atualizado, abra **Gestão → Contas e acessos**, selecione o técnico e escolha **Repor password do técnico…**. Repita a nova password (12 a 200 caracteres) e confirme. O técnico volta a entrar nos seus dispositivos e mantém os reports e acessos.

### Guia rápido de uma intervenção

| Etapa | O que fazer |
| --- | --- |
| 1 · Identificar | Confirme o contrato, o ID do carregador, a morada e o número de série. |
| 2 · Registar | Abra **Nova intervenção** ou retome o rascunho existente. Preencha os grupos e associe as evidências a cada pergunta. |
| 3 · Validar | Abra **Rever report** e resolva os itens por validar. |
| 4 · Entregar | Escolha **Concluir report**, sincronize e confirme a receção pelo servidor. |

### Trabalhar no computador

Selecione contratos, carregadores e respostas com o rato. Use Tab para mudar de campo e confirme a seleção antes de escrever.

Em **PCVEs**, o administrador pode usar **Importar Excel** ou abrir uma ficha e escolher **Editar ficha**.

Na pré-visualização do Excel, confira o ID e o número de série, incluindo os zeros à esquerda. Se a ligação falhar ao confirmar, repita a confirmação na mesma pré-visualização. A app recupera o resultado da importação e conserva as alterações entretanto feitas por outro administrador. Uma nova pré-visualização inicia outra importação.

Anexe fotografias, vídeos e a imagem da assinatura a partir do computador. Alargue a janela para espaçar os controlos.

## 03 Escolher o contrato e o carregador

1. Em **Contratos**, abra o seletor e use **Pesquisar contrato ou cliente**. Pode limitar a lista a **Preventivas** ou **Corretivas**. Escolha o contrato e, se tiver rede, use **Atualizar**.

2. Procure o carregador pelo ID, número de série, morada, modelo ou CPE. O funil junto à pesquisa permite escolher **Todos os IDs**, **IDs com reports fechados**, **IDs sem reports**, **IDs com rascunho** ou **IDs com reports**. Limpar a pesquisa mantém o filtro.

3. Confirme os dados do cartão. Quando disponível, o botão com a seta de navegação abre a localização numa aplicação externa.

4. Escolha **Nova intervenção** para criar um relatório. Para continuar trabalho já iniciado, abra o botão **Rascunho** correspondente. Um relatório **Fechado** permite consultar a intervenção concluída.

O número de cada opção conta os IDs do contrato antes da pesquisa. Um ID com dois rascunhos conta uma vez em **IDs com rascunho**. Se também tiver um relatório fechado, aparece nas duas categorias e conta uma vez em **IDs com reports**.

### Alterar um contrato de preventivas (administrador)

Em **Gestão → Contratos de preventivas**, selecione o contrato e escolha **Modificar contrato**. Corrija a empresa, o ano, o semestre ou o tipo e escolha **Guardar alterações**. A app apresenta o nome formado a partir desses campos. Os IDs e o histórico continuam associados ao mesmo contrato. Se outro administrador já o tiver alterado, atualize os dados e reveja os campos antes de voltar a guardar.

Em **Gerir IDs do contrato**, pesquise um ID ou abra o funil. O filtro desta janela é independente do filtro de **Contratos**.

### Atualizar os IDs por Excel

1. Em **Gestão**, abra os IDs do contrato de preventivas ou de corretivas. Escolha **Exportar Excel** e guarde a folha. Mantenha os cabeçalhos e os IDs como texto, incluindo os zeros à esquerda.
2. Corrija os dados e escolha **Importar Excel** no mesmo contrato. Pode deixar na folha apenas as linhas a atualizar. Os IDs omitidos continuam no contrato e os relatórios associados mantêm-se.
3. Use uma só coluna de operador. Para substituir o operador em todas as linhas, preencha **Operador atual**. Indique cada quantidade de tomadas uma única vez, por exemplo **2 x CCS2**.
4. Verifique os campos da ficha partilhada e os **campos adicionais** na pré-visualização. Se alguém alterar os dados entretanto, reveja a folha e repita a pré-visualização. Os dados de identificação já verificados ficam protegidos.

A potência e a limitação de potência usam **kVA**. A correção da unidade mantém o número registado. Por exemplo, uma ficha antiga com 50 kW passa a indicar 50 kVA.

Nas corretivas, os IDs têm de existir no catálogo. Também pode usar a lista original sem cabeçalho. Para voltar a incluir um ID retirado, escolha **Recuperar**.

### Consultar IDs de PCVEs

O histórico do PCVE inclui os relatórios que pode consultar através das suas ordens de trabalho. Em **PCVEs**, abra um dos **Relatórios associados**. A seta de regresso volta ao mesmo ponto da ficha. O ID é permanente. Os contratos partilham a ficha técnica do PCVE. **Retirar** mantém a ficha central do PCVE. O ID e os relatórios desse contrato podem ser recuperados durante 14 dias. No cartão, **Fechado 30_03_16** indica 30 de março entre as 16h00 e as 16h59, seguido do nome do relatório.

Na ficha do PCVE, o administrador escolhe **Editar ficha**. Introduza a **Potência (kVA)**. Em **Adicionar tomada / ficha**, selecione uma opção por cada conector físico. Escolha **CCS1** ou **CCS2** conforme a ficha. Um registo antigo com a indicação **CCS** corresponde a **CCS2**.

### Evitar registos duplicados

Retome o rascunho do trabalho em curso, mesmo que a ligação falhe.

Se surgir **Falha ao criar rascunho**, verifique o armazenamento do dispositivo. Escolha **Voltar à lista** e selecione novamente **Nova intervenção**. A app abre o novo rascunho quando consegue guardá-lo.

O cartão **Concluído** indica que esse PCVE tem uma intervenção fechada no contrato. Confirme a entrega no estado de sincronização do próprio relatório.

### Ordens de trabalho

Em **Ordens de trabalho**, o técnico vê as ordens que lhe foram atribuídas. O administrador vê as suas ordens e as que segue. Para acompanhar outra ordem, escolha **Ver OTs que não sigo**, abra a ordem e escolha **Seguir**. Use **Voltar às minhas OTs** para regressar à lista habitual.

Em **As minhas ordens**, pesquise pelo código da OT, ID do PCVE, contrato ou nome do técnico. Em cada linha, veja o início, o prazo e o progresso da ordem. A contagem inclui as intervenções marcadas como inválidas. Abra a ordem para ver a equipa e as visitas. Em cada visita, expanda **Informação do ID** para consultar a ficha e as notas do contrato. **Operador** identifica quem opera o PCVE e **Cliente** identifica o cliente do trabalho. Podem ser entidades diferentes.

Para criar uma ordem como administrador, escolha **Nova ordem**.

1. Indique o início e o prazo. Escreva as datas no formato ano-mês-dia.
2. Em **Técnicos**, selecione quem vai executar o trabalho.
3. Em **Intervenções**, escolha **Adicionar intervenção**. Pesquise pelo ID, pela referência ou pelo contrato. Selecione a visita e repita para acrescentar outras. Confirme a lista antes de escolher **Guardar ordem** ou **Planear rota antes de guardar**.

Para ajustar a sequência, use as setas junto de **Retirar**. Em **Editar ordem** pode ajustar o prazo, a equipa e as intervenções por fazer. Se a ordem mudar durante a edição, escolha **Rever alterações**. A app conserva os seus ajustes e recebe os campos que só mudaram no servidor. Nos campos alterados dos dois lados, escolha **Usar valor do servidor** ou **Manter o meu valor** antes de guardar. Depois do início, a data inicial fica fixa. Um ID com rascunho em curso permanece na ordem. Antes do dia de início, **Cancelar ordem** e **Confirmar cancelamento** libertam os IDs pendentes. A ordem é eliminada 24 horas após o cancelamento. Os relatórios e os anexos já guardados são conservados. Numa ordem concluída pode escolher **Deixar de seguir**.

A partir do dia de início em Lisboa, o técnico pode escolher qualquer ID e **Abrir intervenção**. Para trabalhar sem rede, atualize a ordem após o início enquanto ainda tem ligação. O seu rascunho offline aparece como **Em preenchimento · por sincronizar**. **Consultar rascunho** abre o trabalho do colega identificado na ordem. **Consultar cópia local em conflito** abre o seu trabalho da mesma visita. Se o ID ficar temporariamente indisponível, **Recuperar rascunho local** abre a cópia guardada no dispositivo. Em ecrãs baixos, percorra a visita até esse botão. Após a reposição do ID ou da atribuição, sincronize para retomar a mesma visita. Para entregar o trabalho a outro técnico, escolha **Guardar cópia para entrega**. O ZIP inclui as respostas e os anexos disponíveis no dispositivo. Se a intervenção for impossível, escolha **Assinalar impedimento**, escreva o motivo e confirme em **Marcar inválida**. A ação fica indisponível enquanto o ID estiver retirado ou o contrato estiver no lixo. O administrador pode planear uma nova visita com um rascunho próprio. A última tarefa resolvida regista a hora de fecho. **Recuperar rascunho** abre uma cópia anterior para consulta. **Relatório removido** identifica um documento apagado após o fecho.

Quando perder uma atribuição ou o servidor apagar um report que ainda tem alterações locais, procure **Cópias locais para recuperação** na lista de ordens. Abra a cópia para consulta e escolha **Guardar cópia para entrega** para exportar as respostas e os anexos disponíveis neste dispositivo. Se o administrador retirar um ID do contrato, peça-lhe que recupere o ID para retomar o relatório no servidor.

O criador segue a ordem automaticamente. Os restantes administradores podem escolher **Seguir** e qualquer administrador pode gerir a ordem. No desktop, a app descarrega os relatórios e as evidências das ordens seguidas para consulta local enquanto a sessão está iniciada.

Se a app confirmar que a ordem foi guardada mas não conseguir mostrar o detalhe, escolha **Atualizar detalhe** para abrir a mesma ordem.

### Planear e acompanhar uma rota

1. Ao criar a ordem, escolha **Planear rota antes de guardar**. Numa ordem existente, abra **Planear rota**. Escolha uma Sede ou um local de repouso para a partida e outra opção do catálogo para a chegada. Pode usar o mesmo local nos dois extremos. Em **Criar local**, indique o nome, a morada e as coordenadas e acrescente uma descrição.
2. Confirme a hora de partida e a duração de cada intervenção. Os valores iniciais são a hora de início da ordem e duas horas por ID. Quando a lista de locais não carregar, escolha **Tentar novamente**. Na agenda, consulte o tipo de intervenção e a referência, quando disponível, para distinguir visitas ao mesmo PCVE. A TomTom estima o tempo de viagem e o atraso por trânsito entre locais distintos. A agenda identifica a TomTom quando apresenta uma previsão. Para pontos coincidentes ou viagens inferiores a dois minutos, o tempo apresentado é zero.
3. Para visitar uma Sede ou um alojamento entre intervenções, escolha **+ Paragem**, o local e os minutos de permanência. Para terminar o dia, escolha **Dia seguinte**, o local de pernoita e a hora de saída desse local na manhã ou tarde seguinte. Pode editar, mover ou remover os dois tipos de paragem. Ao remover uma passagem de dia, as etapas prosseguem no mesmo dia.
4. Consulte a hora prevista de chegada final. Se coincidir com o fim da ordem ou o ultrapassar, ajuste o plano ou prolongue o prazo da ordem. Confirme em **Guardar ordem com rota**. Para retirar só o plano, use **Remover rota**. Os IDs conservam a ordem e pode voltar a planear a rota.
5. Se mudar os IDs, a sua ordem, as datas ou as horas da ordem, abra **Rever rota**. Alterar a morada ou as coordenadas de um local também pede revisão nas rotas pendentes que o usam. A app recalcula os trajetos e horários afetados. As etapas realizadas conservam o local registado nessa altura.
6. Com ligação ao servidor, o técnico abre **Ver rota** e usa **Registar chegada** ou **Registar saída** na etapa indicada. Depois da última intervenção, registe a chegada ao destino final. Para acertar, anular ou repor um registo, o administrador abre a etapa e indica o motivo. No histórico, consulte a hora original, o autor do registo e a sequência de correções com autor, data e motivo.

### Corretivas e comissionamentos

Abra **Corretivas** ou **Comissionamentos** para procurar pedidos pelo ID do posto, pela referência ou pelo contrato. Para ver apenas os pedidos de um posto, abra primeiro a ficha em **PCVEs** e escolha o tipo de intervenção.

Para criar um pedido, inicie sessão com ligação ao servidor. Se aparecer **Escolher PCVE**, procure o posto pelo ID, pela morada ou pelo número de série e confirme o PCVE. Se o pedido indicar **Ordem de trabalho**, escolha **Abrir ordem** junto do código da OT. Use **Voltar** para regressar ao pedido.

Para criar um contrato, o administrador abre **Gestão → Contratos de corretivas** e escolhe **Criar contrato de corretivas**. Preencha o cliente, o nome e as datas. Use a primeira folha de um ficheiro XLSX com um ID já registado por linha na coluna A, sem cabeçalho. Um ID desconhecido ou repetido impede a importação de toda a folha.

O nome segue o formato **Ano_Cliente_NomeContrato**, com o ano do início. As datas podem começar a partir de 1 de janeiro do ano atual. A data final pode coincidir com o início ou chegar ao segundo aniversário. Ambos os dias contam para a cobertura do PCVE.

Para corrigir o cliente, o nome ou as datas, escolha **Modificar contrato** e confirme em **Guardar alterações**. Os IDs mantêm-se associados. O catálogo e as novas visitas mostram o cliente atualizado. As visitas já planeadas mantêm o cliente anterior.

1. Em **Corretivas**, escolha **Nova corretiva**. O técnico cria a sua própria corretiva fora de contrato. Para o administrador, a app sugere o contrato válido com início mais recente. Pode escolher outro contrato válido ou **Sem contrato**.
2. Como administrador, escreva as **Notas para o técnico** e escolha **Criar corretiva**. Atribua-a na criação ou em **Guardar atribuição**. Para a incluir numa ordem, pesquise **COR-…**.
3. O técnico abre a visita atribuída pela ordem, quando existe. Para entregar um rascunho sincronizado, o administrador escolhe o novo técnico e **Transferir atribuição e rascunho**. A referência, as notas, o rascunho e os anexos enviados seguem juntos.

Em **Técnico responsável**, se aparecer **Técnico indisponível na lista**, aguarde a atualização dos utilizadores. Se a mensagem persistir, confirme a conta do técnico. Escolha **Sem atribuição individual** apenas se quiser retirar a atribuição.

Se vir **Rascunho · por sincronizar**, escolha **Abrir rascunho**. Se o pedido já tiver uma ordem, escolha **Abrir ordem** e retome a mesma visita. **Fechado · por sincronizar** indica que falta enviar o fecho. Depois da confirmação, use **Consultar relatório** na ordem.

A contagem da ordem inclui os fechos já confirmados. Se aparecer **A aguardar atualização**, volte a ligar-se ao servidor para receber o estado final da ordem.

Para comissionar um PCVE, escolha **Comissionamentos → Novo comissionamento**, confirme o posto e escolha **Criar comissionamento**. O técnico pode criar o seu próprio comissionamento para um PCVE a que tenha acesso. O administrador pode incluir o comissionamento numa **Nova ordem** ou **Editar ordem**. Pesquise pelo ID do PCVE ou pela referência **COM-…**. Uma ordem pode juntar preventivas, corretivas e comissionamentos do mesmo PCVE. O técnico abre o comissionamento pela ordem quando esta começa. O comissionamento continua sem contrato e usa o mesmo formulário preventivo que a corretiva. O tipo de intervenção aparece no PDF.

### Apagar e recuperar pedidos ou IDs (administrador)

| O que foi retirado | Como recuperar com ligação ao servidor |
| --- | --- |
| Pedido de corretiva ou comissionamento · **48 horas** | Na ficha de um pedido por fazer ou com rascunho, escolha **Apagar pedido** e escreva **APAGAR**. Na lista do mesmo tipo, escolha **Recuperar pedidos apagados** e **Recuperar pedido**. O rascunho e os anexos sincronizados voltam com o pedido. Um pedido com report fechado fica protegido. |
| ID de preventiva · **14 dias** | Em **Gestão → Contratos de preventivas → Gerir IDs do contrato**, escolha **Recuperar IDs retirados** e **Recuperar**. Reimportar o mesmo ID por Excel dentro do prazo também repõe os relatórios. Depois do prazo, a reimportação permite novos trabalhos nesse ID. |
| ID de corretiva · **14 dias** | Em **Contratos de corretivas**, abra **Gerir IDs** do contrato. Junto do ID retirado, escolha **Recuperar**. Voltam a cobertura, os pedidos que foram retirados com ela e os respetivos relatórios e anexos. |

Consulte a data e hora limite na lista. Um pedido apagado separadamente mantém o seu prazo de 48 horas. Se também retirou o ID da corretiva, recupere primeiro o ID e depois o pedido dentro desse prazo.

Atualize a lista de IDs se outro administrador tiver recuperado o ID entretanto. Enquanto o contrato de preventivas estiver no lixo, as visitas ficam pendentes. Se o servidor eliminar definitivamente o contrato ou um pedido, regista um impedimento em cada visita pendente afetada e avisa quem segue a ordem. A ordem fica concluída quando já não há visitas pendentes.

## 04 Preencher e navegar no relatório

Confirme o ID do carregador e o estado no topo. Clique num separador ou em **Grupos** para mudar de secção. Escolha **Opções** no topo. Confirme o identificador acima de **Opções do report** antes de sincronizar ou gerir o relatório. Use **Rever report** para identificar o que falta preencher ou anexar.

| Ordem | Grupo | Conteúdo |
| --- | --- | --- |
| 1 | SEG | Segurança |
| 2 | SITE | Posto de carregamento |
| 3 | QVE | QVE e botoneira |
| 4 | EST | Estado geral do equipamento |
| 5 | MAN | Manutenção e medições |
| 6 | CARG | Ensaios de carregamento |
| 7 | FIN | Informações finais e técnico |

**OK** regista conformidade; **NOK** regista uma não conformidade; **N/A** significa que o item não é aplicável. Quando escolher NOK, descreva o problema nas observações. Em SEG.02 a SEG.06, o campo aparece automaticamente para NOK; em SEG.02 e SEG.04, aparece também para N/A. Não existe botão de observação nestas perguntas.

### Verificar as respostas iniciais

Num relatório novo, **SEG.02, SEG.03, SEG.04 e SEG.06** começam com **OK**. **SEG.05 e MAN.03** começam com **N/A**. Em **MAN.02**, a app só propõe N/A quando reconhece todos os conectores e são todos AC. Confirme cada resposta no local e corrija o que for necessário. Se apagar uma resposta, a app conserva essa escolha ao reabrir o rascunho.

Em **MAN.16 a MAN.19**, ao escolher N/A, a app sugere «Não realizado». Ao começar a editar uma sugestão ou ao mudar a resposta, a app retira a sugestão intacta. Conserva as observações que escreveu ou alterou.

## 05 Registar medições e avaliações

### Ler o instrumento e guardar o valor

Abra o campo de **MAN.04 a MAN.10, MAN.13, MAN.14 ou MAN.16 a MAN.20**. A primeira fotografia da pergunta aparece junto ao valor. Se estiver apenas no servidor, descarregue-a para a consultar. Pode preencher a medição sem fotografia e anexar a evidência obrigatória antes de concluir.

Use a roda do rato para ampliar a fotografia e arraste com o botão esquerdo para centrar o visor. Pode continuar a escrever com a imagem ampliada. Escolha **Guardar** para aplicar o valor ou **Cancelar** para conservar a leitura anterior. Ao reabrir, volta a ver a imagem completa. A fotografia original mantém-se intacta.

![Leitura de MAN.04 com a fotografia do instrumento. Dados fictícios.](manuals/images/medicao-desktop.png)

Nos campos de medição, introduza o resultado do instrumento. Quando existirem botões OK e NOK junto ao valor, estes registam uma **avaliação separada**. Selecionar OK ou NOK não substitui a leitura obrigatória.

| Campos | Como preencher |
| --- | --- |
| MAN.02 | Selecione OK, NOK ou N/A. NOK exige uma observação. N/A não exige observação. |
| MAN.04 a MAN.10 | Introduza a tensão em V. Aceita vírgula ou ponto decimal, até 3 algarismos antes do separador e 2 casas decimais. |
| MAN.11 | Indique o calibre configurado em **mA**, até 6 algarismos, sem casas decimais; deve ser superior a zero. |
| MAN.12 | Escolha **I · Instantâneo** ou **S · Seletivo**. Vazio ou zero indica instantâneo. Para um atraso personalizado, escreva o tempo em ms. Pode indicar NA. Fotografia opcional. |
| MAN.13 | Introduza a intensidade medida em **mA**, até 6 algarismos, sem casas decimais, ou selecione N/A. **Anexe uma fotografia quando aplicável. Em N/A, a fotografia é opcional e a observação é obrigatória.** A avaliação é calculada quando MAN.11 contém um calibre válido. |
| MAN.14 | Introduza o tempo medido em ms. No modo instantâneo, 0 a 300 ms inclusive dá OK. No seletivo, 130 a 500 ms inclusive dá OK. Fora do intervalo, a app marca NOK. |
| MAN.16 a MAN.19 | No campo **Valor medido (ou NA)**, introduza o resultado do isolamento. São possíveis leituras do instrumento como **>500 MΩ** ou **OL**, além de N/A. |
| MAN.20 | Introduza a resistência de terra em Ω, até 5 algarismos inteiros e 2 casas decimais, ou selecione N/A. Ao selecionar N/A, o campo do valor mostra **NA**. A avaliação é calculada a partir de MAN.11, sem substituir a leitura. |
| MAN.21 | Selecione OK, NOK ou N/A. |

### Intensidade diferencial e resistência de terra

**1 A = 1000 mA; 0,03 A = 30 mA.** Em MAN.11 e MAN.13, a vírgula ou o ponto ficam visíveis com um aviso. Escreva um valor inteiro em mA para validar a leitura. Em rascunhos antigos, valores com unidade explícita são convertidos quando possível; um valor sem unidade ou ambíguo é mostrado como **Valor anterior** e deve ser confirmado em mA.

Com MAN.11 válido, MAN.13 fica **NOK** se a leitura for menor ou igual a 50% ou maior ou igual a 105% do calibre configurado. Entre esses limites, fica OK. Exemplo: para 300 mA, 150 mA e 315 mA são NOK. A app sugere «Proteção diferencial não dispara».

Em MAN.12 e MAN.14, **1s = 1000ms**. Nos modos instantâneo e seletivo, a medição determina a avaliação. Com um atraso personalizado, a app sugere **OK** até ao valor configurado inclusive e **NOK** acima dele. Pode escolher a outra avaliação. A escolha fica guardada para esse limite e essa medição. Alterar o limite ou introduzir outra medição numérica gera nova sugestão. Se escolher **Leitura indisponível (NA)** após definir manualmente OK ou NOK, mantém a avaliação e a fotografia obrigatória. Por exemplo, com 400 ms configurados, uma leitura de 400 ms sugere OK e 401 ms sugere NOK. OK e NOK exigem fotografia. NOK exige também uma observação. Nos modos fixos, uma leitura indisponível permite registar uma falha justificada. Se não realizou o teste, escolha **N/A** e indique o motivo. A fotografia fica opcional.

Para MAN.20, a app usa por agora **R máximo = 50 / (MAN.11 / 1000)**, em Ω. Acima desse limite, marca NOK e sugere «Valor de terra de proteção elevado e acima do limite para o calibre da proteção diferencial configurada». Até ao limite, marca OK; se a leitura também for superior a 50 Ω, sugere «Valor de terra de proteção elevado mas dentro de limites para o calibre da proteção diferencial configurada». Para 300 mA, 166,66 Ω fica OK e 166,67 Ω fica NOK. A igualdade ao limite é aceite.

**O critério temporário de 50 V não cobre todas as instalações.** As RTIEBT, 413.1.4.2, estabelecem RA × Ia ≤ 50 V no esquema TT. O Guia Técnico CTE64, edição 3, 5.3.2 (página 28), prevê **25 V** para postos acessíveis ao público no exterior. Consulte as referências na secção 16; confirme o caso aplicável antes de interpretar o resultado.

Mudar MAN.11 recalcula MAN.13 e MAN.20. O servidor verifica o mesmo cálculo ao guardar e fechar. N/A retira a avaliação calculada; voltar a uma medição exige uma leitura válida. Uma avaliação NOK exige observação e, quando aplicável, fotografia.

### Indicações de tensão fora do intervalo

| Medição | Intervalo de referência da app |
| --- | --- |
| MAN.04 a MAN.06 | 360 a 440 V, inclusive |
| MAN.07 a MAN.09 | 207 a 253 V, inclusive |
| MAN.10 | Valores iguais ou superiores a 50 V são assinalados fora do intervalo. |

Uma tensão fora do intervalo pode ser registada e fica assinalada. A indicação ajuda a revisão e não substitui a avaliação técnica.

## 06 Adicionar fotografias e vídeos

1. Abra a pergunta a que a evidência pertence. Confirme o código antes de anexar o ficheiro.

2. Escolha **Adicionar fotografia** e selecione o ficheiro no computador. Para vídeo, abra **Outros anexos**, confirme o código da pergunta e escolha **Adicionar vídeo**. Para escrever uma nota opcional, clique em **Adicionar observação**.

3. Se o seletor permitir, escolha vários ficheiros. Aguarde o processamento e leia o resultado: um ficheiro recusado não impede o processamento dos restantes.

4. Verifique a miniatura e a legibilidade do detalhe relevante. Uma fotografia do equipamento deve permitir identificar claramente o que pretende comprovar.

### Consultar e corrigir uma evidência

Abra a fotografia pela lupa ou pela miniatura. Use a roda do rato sobre o detalhe e arraste com o botão esquerdo para deslocar a imagem. Ao retirar o ponteiro da área de visualização, volta a ver a fotografia inteira. Num ecrã multitoque, afaste dois dedos para ampliar e levante-os para repor a imagem. A ampliação é temporária e preserva a fotografia original.

Use **Editar fotografia** para abrir a pré-visualização. A **seta circular** roda 90° para a direita. Para recortar, clique no **símbolo de recorte** e arraste os cantos da seleção. O botão fica colorido quando ativo. **Repor** desfaz os ajustes e **Cancelar** sai sem alterar a fotografia. **Guardar** aplica os ajustes em conjunto. A fotografia mantém a posição entre as imagens do item e o original da galeria fica intacto. Também pode ampliar ou eliminar a fotografia. Se ainda não estiver no dispositivo, descarregue-a primeiro.

Os vídeos têm controlos de reprodução ou descarga. Confirme o enquadramento e a duração antes de enviar. A assinatura não pode ser recortada nem rodada; para a substituir, registe uma nova assinatura em FIN.02.

| Tipo ou limite | Utilização |
| --- | --- |
| Fotografias | Prefira JPG/JPEG ou PNG. Limite por ficheiro: 20 MiB. |
| Vídeos | MP4 ou 3GP, até 120 segundos e 60 MiB por ficheiro. |
| Total por relatório | Até 200 evidências e 400 MiB no conjunto dos ficheiros. |

**Evidência obrigatória significa sempre fotografia:** um vídeo não cumpre este requisito. Em MAN.16 a MAN.20, anexe uma fotografia para OK e NOK; em N/A, escreva uma observação. Associe uma fotografia à própria pergunta que a exige. N/A dispensa a fotografia, incluindo em **MAN.13 e MAN.14**.

### Fotografias antes e depois da manutenção

Em **EST.01**, registe o interior, exterior e estado de limpeza antes da tarefa, mostrando todos os componentes. Em **MAN.23**, registe as mesmas vistas e a limpeza depois da manutenção. **EST.10 foi retirado**. EST.13 verifica apenas o tarifário e EST.16 apenas os autocolantes da DGEG.

### Observações gerais opcionais

**SEG.07**, **SITE.06**, **QVE.14**, **EST.18**, **MAN.24**, **CARG.07** e **FIN.03** permitem observações, fotografias e vídeos sem botões OK/NOK/N/A. Podem ficar vazios. Em **SEG.02 a SEG.06** não existem novos anexos nem botão de observação. A observação é obrigatória para NOK e, em **SEG.02 e SEG.04**, também para N/A.

## 07 Registar o nome e a assinatura

Em **FIN.02**, introduza o nome do técnico antes de utilizar os controlos de assinatura. Confirme o nome antes de assinar: alterá-lo invalida a assinatura anterior.

Pode guardar ou substituir a assinatura durante a sincronização em segundo plano. O envio em curso não elimina a nova assinatura; confirme depois que todos os envios terminaram.

Em **FIN.02**, pode escrever uma observação. Os botões gerais de fotografia e vídeo não aparecem; utilize os controlos próprios para a assinatura.

### Assinar no ecrã

1. Escolha **Assinar** para abrir a área de desenho.

2. Desenhe a assinatura com o rato. Se necessário, escolha **Limpar** e repita o desenho antes de guardar.

3. Escolha **Guardar** e verifique que a assinatura ficou associada ao nome correto.

### Anexar uma fotografia no desktop

Escolha **Anexar fotografia da assinatura** e selecione uma imagem JPG ou PNG no computador. Utilize uma imagem nítida, com a assinatura bem enquadrada. Esta opção regista a imagem como assinatura do técnico, com o nome e a data associados.

Uma fotografia anexada a outra pergunta não substitui a assinatura de FIN.02. Para substituir a assinatura, volte a utilizar o controlo próprio. **A assinatura do técnico em FIN.02 é obrigatória para fechar o report.** Pode guardar um rascunho sem assinatura. Confirme que a assinatura corresponde ao nome indicado; se alterar o nome, assine novamente.

![Nome do técnico e botão Assinar em FIN.02. Dados fictícios.](manuals/images/assinatura-desktop.png)

## 08 Copiar dados de outro carregador

A app permite reutilizar dados de **outro carregador do mesmo contrato**. Confirme no local se os resultados continuam aplicáveis ao equipamento de destino. A cópia não altera o relatório de origem.

| Opção | O que é copiado |
| --- | --- |
| Copiar QVE de outro carregador… | Todo o grupo QVE, incluindo QVE.14, com respostas, observações e fotografias/vídeos associados. |
| Copiar Medições de outro carregador… | MAN.04 a MAN.10 e MAN.20, com observações e evidências. A app volta a avaliar a resistência de terra com o valor de MAN.11 do destino. |

1. No relatório de destino, abra o grupo **QVE** ou **MAN** e escolha o botão violeta de cópia.

2. Abra a lista de origem pela seta. Os IDs com o mesmo prefixo e números mais próximos aparecem primeiro. Confira o carregador, o estado, a data e os códigos que serão substituídos.

3. Escolha **Copiar** para substituir o QVE ou as medições indicadas. A origem fica intacta. Se as perguntas dos dois grupos forem incompatíveis, a app conserva o destino. Para desistir antes da cópia, escolha **Cancelar**.

4. Aguarde o resultado da operação e reveja os valores, as observações e as evidências no destino. Complete ou corrija o que não se aplica. Depois de copiar as medições, pode preencher **MAN.13** sem voltar a **MAN.11**.

### Copiar QVE e medições de origens diferentes

Pode pedir a cópia do outro grupo enquanto a primeira está em curso e escolher uma origem diferente. A segunda operação aguarda a conclusão da primeira. Pode continuar a editar os campos que não estão a ser substituídos.

**Mantenha a app aberta até terminar.** O pedido em espera não é conservado após reiniciar a aplicação. Durante a cópia, o fecho do relatório e a mudança de relatório ou de sessão ficam limitados.

### Se a cópia não terminar

Pode ser necessária Internet para descarregar evidências da origem. Se ocorrer um erro na preparação, a app conserva os dados anteriores no âmbito de destino. Leia a mensagem, confirme a ligação e repita a operação quando necessário. Não crie outro relatório apenas para contornar a falha.

## 09 Rever e concluir a intervenção

1. **Abra a revisão.** No rodapé, escolha **Rever report**. A lista indica os itens por validar, incluindo observações demasiado longas. Em ecrãs baixos, percorra a lista e use **Abrir item** para ir à pergunta ou **Voltar ao report** para sair da revisão.

2. **Corrija cada pendência.** Escolha **Abrir item** para regressar à pergunta. Preencha a resposta ou leitura, a observação exigida e a fotografia em falta.

3. **Repita a revisão.** Confirme que já não existem itens por validar. A conclusão fica disponível quando os requisitos estão cumpridos e as operações de cópia/anexação terminaram.

4. **Conclua a intervenção.** Escolha **Concluir report** quando os dados estiverem corretos. Em seguida, sincronize e confirme o estado do envio.

### Pendências que merecem atenção

**NOK:** exige uma observação. **N/A:** exige motivo em SEG.01, SEG.02, SEG.04; SITE.02 a SITE.04; QVE.02, QVE.04, QVE.09 a QVE.12; EST.01, EST.15, EST.16, EST.17; MAN.13 a MAN.20, MAN.22, MAN.23; cada ensaio CARG.01 e, no comissionamento, CARG.05. **MAN.02:** N/A não exige observação. **MAN.13 e MAN.14:** N/A exige motivo, mas dispensa fotografia. Em SEG.02 a SEG.06, o campo obrigatório aparece automaticamente, sem botão de observação.

Uma medição com apenas OK/NOK pode continuar incompleta. Um vídeo, ou uma fotografia colocada noutra pergunta, não resolve uma fotografia obrigatória em falta.

As sugestões de observação para N/A estão listadas na secção 14.

### Fechar pelo técnico e acertar as horas

Se o técnico se esqueceu de fechar o relatório, confirme primeiro que sincronizou o trabalho. Como administrador, abra o rascunho do técnico, escolha **Fechar pelo técnico…** no menu do report e confirme em **Fechar agora**. O servidor usa a hora desse momento e apenas os dados que recebeu. Continuam a ser necessárias as respostas, fotografias e assinaturas obrigatórias.

Para corrigir o horário, abra o relatório fechado e escolha **Editar início e fim…**. Indique as datas e horas locais do dispositivo no formato **DD/MM/AAAA HH:mm:ss** e escolha **Guardar datas**. O relatório mantém o ID, o técnico e os anexos. A alteração fica registada. Se outra pessoa tiver feito alterações, atualize o relatório antes de repetir.

### Depois do fecho

O relatório fechado passa a ser consultado como registo da intervenção. Para corrigir o conteúdo, um administrador pode criar uma cópia no computador. Essa cópia passa ao formulário e às regras atuais. O original mantém-se até a correção ser aceite. O estado de fecho no dispositivo pode anteceder a confirmação pelo servidor. Antes de considerar o trabalho entregue, siga a verificação da secção 10.

## 10 Confirmar a sincronização

A app tenta enviar o rascunho logo que o cria. Enquanto preenche o relatório, guarda as alterações no dispositivo. Uma pausa ou mudança de grupo mantém as alterações locais. Ao sair do relatório, mudar de intervenção ou contrato ou concluir o trabalho, a app volta a tentar o envio. Respostas e ficheiros podem chegar em momentos diferentes. Escolha **Sincronizar** no rodapé para pedir o envio. O número entre parênteses indica os reports pendentes. Acompanhe o envio no estado da operação.

No Windows, pode fechar a janela pelo **X** durante um descarregamento. A Lem continua na área de notificação. Com sessão iniciada, atualiza a lista de contratos, os carregadores do contrato selecionado e a base de IDs de PCVEs ao fechar a janela e depois a cada 15 minutos, enquanto o computador estiver ativo. Para voltar ao mesmo relatório, abra a Lem pelo atalho ou pelo ícone junto ao relógio. Para terminar o processo, clique nesse ícone com o botão direito e escolha **Sair**.

| Indicação | O que significa e o que fazer |
| --- | --- |
| A guardar no dispositivo… | A gravação local ainda está em curso. Aguarde. |
| Guardado no dispositivo · por sincronizar | Existem alterações guardadas apenas neste dispositivo. Conserve os dados e sincronize quando tiver ligação. |
| Sincronizado | O relatório não apresenta alterações locais pendentes. Depois de concluir, confirme também que o fecho foi aceite pelo servidor e que não existe erro de envio. |
| A enviar / transferência em curso | Aguarde as respostas e as evidências. Consulte **Estado da operação** no menu do relatório. |
| Erro ao guardar · mantenha a app aberta | Não limpe dados, não desinstale e não reinicie por iniciativa própria. Registe a mensagem e contacte o suporte. |

### Confirmar a entrega

1. Confirme a ligação à Internet e a sessão da conta. Após reabrir a app, pode ser necessário voltar a **Entrar**, mesmo que os dados locais continuem visíveis.

2. Peça **Sincronizar** e aguarde o fim das operações. Corrija qualquer mensagem que exija intervenção.

3. Verifique que o relatório está fechado, sincronizado e sem erro de envio. Quando houver dúvida, consulte a versão do servidor antes de limpar cópias ou mudar de dispositivo.

### Quando a rede falha

Conserve o relatório existente e tente novamente com ligação estável. Não apague um rascunho, não limpe os dados da app e não crie duplicados para resolver uma falha temporária de envio.

Se uma ordem futura adiar o envio, a app conserva o rascunho e volta a tentar quando a ordem começa ou é cancelada. Use **Sincronizar** para verificar de imediato.

## 11 Preparar o trabalho sem rede

### Antes de ficar sem ligação

1. Entre na conta com rede e atualize o contrato. Abra os relatórios de que vai precisar para confirmar que estão disponíveis no dispositivo.

2. No menu do relatório, escolha **Descarregar todas as evidências**. Confirme a descarga e aguarde o resultado.

3. Abra algumas fotografias/vídeos necessários para verificar a disponibilidade. A presença da lista ou das miniaturas não garante que todos os originais estejam descarregados.

Os relatórios descarregados por esta opção ficam mantidos offline e protegidos da limpeza automática. Para retirar essa proteção, utilize **Permitir limpeza destas fotografias** no menu do relatório.

### Durante o trabalho sem rede

Pode continuar a trabalhar sobre os dados disponíveis localmente. A cópia de dados de outro carregador e a consulta de evidências dependem de os ficheiros de origem já estarem presentes. As exportações do servidor requerem ligação.

Ao recuperar a ligação, entre novamente na conta se necessário, sincronize e confirme a entrega. Evite editar o mesmo trabalho em vários dispositivos enquanto existem alterações por enviar.

### Proteger os dados no dispositivo

A cache offline da app não é cifrada pela própria aplicação e não exige biometria. Proteja o acesso à conta do sistema e ao dispositivo. A existência de ficheiros locais não substitui uma cópia de segurança. Sincronize e confirme a receção antes de desinstalar ou trocar de dispositivo.

### Libertar espaço com segurança

Em **Conta e ligação → Dados neste dispositivo**, **Limpar cópias locais** remove fotografias e vídeos privados da app que já foram confirmados pelo servidor e cumprem as condições de limpeza. Inclui cópias que estavam mantidas offline. Os relatórios, as respostas e o histórico permanecem disponíveis. As ordens seguidas deixam de descarregar automaticamente as evidências desse report até usar **Descarregar todas as evidências**.

A limpeza não apaga os originais da galeria nem as evidências do servidor. Trabalho pendente, em conflito ou sem confirmação mantém os ficheiros protegidos. Depois da limpeza, será necessária rede para voltar a descarregar os originais removidos.

**Antes de desinstalar, limpar os dados da app ou mudar de computador:** confirme que todo o trabalho foi recebido pelo servidor. Os rascunhos não enviados não são recuperados pela simples reinstalação da app.

## 12 Exportar e consultar o histórico

### Reconhecer perguntas antigas

O código que vê corresponde ao formulário guardado. Pode ser diferente da chave permanente usada nos nomes e caminhos do ZIP. Consulte o formulário incluído no ZIP para os relacionar.

Nas preventivas e corretivas, **EST.06** e **CARG.05** passaram para o histórico. No comissionamento, ambas continuam ativas.

Em **ANT - Registos anteriores**, pode consultar perguntas retiradas do formulário, mesmo que estivessem em branco ou tivessem apenas anexos. As respostas e evidências são só de leitura e ficam fora da contagem e da validação. Uma nova pergunta pode usar o mesmo número sem herdar a resposta anterior.

### Guardar uma cópia para consulta ou entrega

1. Abra um relatório **fechado**, escolha **Opções** no cabeçalho e procure a secção **Exportar**.

2. Escolha **Exportar PDF** para o documento de leitura ou **Exportar PDF e evidências (ZIP)** para o conjunto com os ficheiros originais.

3. Escolha o destino no seletor de ficheiros do sistema e aguarde a confirmação. Abra o ficheiro guardado antes de o partilhar.

| Formato | Conteúdo e utilização |
| --- | --- |
| PDF | A capa contém os logótipos e a identificação. A primeira pergunta começa na página 2, também no PDF dentro do ZIP. Os dados de identificação que excedam a capa aparecem no fim. Os vídeos não são reproduzidos no PDF. |
| ZIP | Inclui o PDF, os dados do relatório e as fotografias/vídeos originais organizados por pergunta. Utilize-o quando a entrega exigir os ficheiros originais. |

### Que dados aparecem na exportação?

Se corrigiu o nome do contrato, a morada ou os dados do equipamento, volte a exportar com ligação ao servidor. O PDF e o ZIP do relatório atual usam a identificação atualizada. Nas preventivas, o nome sugerido segue o formato **ID_Contrato**. Uma revisão escolhida no histórico conserva a identificação dessa revisão.

Sem rede, a app usa os dados disponíveis no dispositivo. A exportação mantém as respostas, o técnico, as datas e as assinaturas guardadas. Os ficheiros já entregues ficam como estavam.

No PDF, duas fotografias seguidas da mesma pergunta aparecem lado a lado quando há espaço. Cada uma tem a sua legenda. O ZIP mantém os ficheiros originais.

**PDF e ZIP sem rede:** são gerados no dispositivo se o relatório estiver fechado e tiver todas as evidências locais. Se faltarem ficheiros, a exportação usa o servidor e exige ligação, sessão iniciada e relatório sincronizado. Com ligação, a app confirma se o relatório foi substituído ou apagado antes de exportar. Num relatório corrigido que conserve uma assinatura antiga, o PDF identifica-a como **Assinatura histórica** e apresenta o nome e a data quando disponíveis. Confirme o conteúdo antes de o entregar.

### Exportar todos os reports fechados de um contrato

Em **Contratos**, selecione o contrato e escolha **Exportar todos os PDFs…** ou **Exportar todos os ZIPs…**. Indique a pasta de destino: a app cria uma nova subpasta com um ficheiro por report, sem substituir exportações anteriores. Esta opção existe apenas no desktop Windows/Linux.

Depois de alterar o nome do contrato, confirme o novo nome na pasta criada, no resumo e nos ficheiros exportados. Para incluir um ID que ainda está no período de recuperação, recupere-o primeiro. Também são incluídos os seus reports fechados localmente que aguardam sincronização, desde que não estejam em conflito, suspensos ou em correção. A app aproveita evidências locais e descarrega do servidor o que falta para exportar. Exportar não sincroniza esses reports.

Pode continuar noutro report e acompanhar o progresso em **Contratos**. **Cancelar exportação** conserva os ficheiros concluídos. **Abrir pasta** mostra o resultado e o resumo das falhas ou reports por exportar. Se dois reports tiverem o mesmo nome, um fica numa subpasta própria; nenhum substitui o outro.

### Consultar intervenções anteriores

Na lista de carregadores, abra o relatório fechado que pretende consultar. Os relatórios anteriores conservam o formulário e a informação histórica guardados na intervenção. Por isso, podem apresentar uma ordem ou perguntas diferentes das de um rascunho atual.

Em **EST.04**, pode indicar vários números de série do carregador e dos dispensers no mesmo campo; a fotografia desse item é opcional.

Quando existir uma correção de fabricante, modelo ou número de série nos campos EST.02 a EST.04, o fecho aceite pode atualizar a identificação do equipamento. Confirme esses dados com cuidado; não utilize um valor genérico para ultrapassar a validação.

### Comparar duas revisões e recuperar uma versão

Com ligação ao servidor, um administrador em Windows ou Linux pode abrir o relatório fechado e sincronizado e escolher **Opções** → **Histórico de revisões…**. Escolha **Guardar PDF** ou **Guardar ZIP** na linha pretendida. O histórico inclui o fecho, as correções aceites e as alterações de datas. Em relatórios antigos, começa na versão ainda disponível quando a funcionalidade foi instalada.

1. Escolha **Comparar…**. Selecione em **De** a revisão da esquerda e em **Para** a da direita. Escolha **Comparar** para ver o que mudou nesse sentido.

2. Filtre por perguntas, respostas, observações, evidências ou dados do relatório. Uma pergunta arquivada continua disponível no histórico. A comparação identifica alterações nos anexos. Para ver os ficheiros originais, guarde o ZIP da revisão.

![Comparação de duas revisões com mudanças na resposta, na observação e na fotografia. Dados fictícios.](manuals/images/comparacao-desktop.png)

### Restaurar como nova revisão

Para repor uma versão anterior, termine ou cancele qualquer correção aberta. Escolha **Restaurar…** no histórico ou a revisão pretendida na comparação. Confira o número e confirme com **Criar revisão N**. **Cancelar** deixa o relatório como está. Se houver um conflito, atualize o histórico antes de repetir.

A app cria outra revisão com o formulário, as datas, as respostas, as assinaturas e os anexos da versão escolhida. As revisões intermédias continuam disponíveis. O proprietário, a ficha atual do posto e a ligação à ordem mantêm-se. A eliminação definitiva do relatório elimina também as suas revisões.

![A confirmação identifica a revisão de origem e o número da nova revisão. Dados fictícios.](manuals/images/restauro-desktop.png)

### Corrigir um relatório fechado (administrador)

Ao abrir uma correção, a app aplica o formulário e as regras atuais à cópia editável. Verifique as perguntas novas e consulte as retiradas em **ANT**. Uma correção recusada ou cancelada preserva o original.

Esta opção está disponível apenas para administradores em Windows e Linux. Abra o relatório fechado e sincronizado, escolha **Corrigir report fechado…** e edite a cópia criada. Pode corrigir respostas, observações e evidências; use **Editar início e fim…** para alterar as datas e horas. Em **Rever report**, escolha **Guardar correção e substituir original…** e confirme. O original só é substituído quando o servidor aceitar a correção; o relatório continua a pertencer ao técnico original. Cancelar a cópia conserva o original. Ao corrigir um relatório do formulário v7, a intensidade medida e as suas fotografias passam de MAN.12 para MAN.13. Confirme a configuração em MAN.12 e o tempo medido em MAN.14. A correção usa as regras atuais do modo de disparo selecionado. A correção aceite pode ser exportada em PDF ou ZIP com as medições e os anexos correspondentes.

As fotografias, os vídeos e a assinatura já guardados no servidor acompanham a cópia. Pode alterar observações e remover evidências marcadas **No servidor** sem as descarregar. Só precisa de descarregar um ficheiro se quiser ver o seu conteúdo. Ao sincronizar, a app envia apenas os novos anexos e o servidor conserva os restantes. Se remover uma fotografia obrigatória, adicione outra antes de concluir.

Se a gravação das datas falhar, o relatório conserva as datas anteriores e o diálogo mantém os valores introduzidos. Depois de verificar a mensagem, volte a selecionar **Guardar datas**.

Nos formulários muito antigos, os códigos podiam ter outros significados. A secção **ANT - Registos anteriores** conserva essas respostas, observações e evidências. Preencha e valide as perguntas atuais e assine novamente antes de guardar a correção.

Se a sincronização reabrir uma correção antiga que aguardava envio, reveja a cópia em edição. Complete as perguntas novas e confirme o fecho novamente. O relatório original continua disponível até o servidor aceitar a correção.

Se alterar fabricante/marca (EST.02), modelo (EST.03) ou número de série (EST.04), a correção aceite também atualiza a ficha do carregador nos contratos que partilham o equipamento. O servidor compara cada campo alterado com o valor que a ficha tinha ao abrir a cópia. Se o campo tiver mudado entretanto para outro valor, o envio indica o conflito e conserva os dois relatórios. Para voltar a verificar uma correção pendente por este motivo, escolha **Sincronizar**.

A correção recebe um novo identificador interno. As datas corrigidas constam do relatório.

### Criar uma nova intervenção a partir de outra

A opção **Criar rascunho como cópia** cria um relatório independente para revisão. Confirme o carregador, a data, os resultados e todas as evidências antes de concluir o novo trabalho. Uma cópia não comprova, por si só, que os ensaios foram repetidos.

## 13 Resolver dificuldades frequentes

| Situação | O que fazer |
| --- | --- |
| O contrato ou o carregador não aparece | Confirme a conta e o contrato selecionados, limpe a pesquisa e escolha **Atualizar**. Se continuar em falta, peça ao administrador para confirmar a atribuição. |
| Vejo dados locais mas não consigo enviar | Abra a conta e volte a **Entrar**. Confirme a ligação e o endereço do servidor e peça **Sincronizar**. |
| Não consigo concluir | Abra **Rever report** e use **Abrir item**. Confirme leituras, justificações NOK/N/A e fotografias. Verifique o relógio se o fim for anterior ao início. Se atingir o limite de texto, reduza as observações no mesmo rascunho. Em MAN.02, substitua texto de um rascunho antigo por OK, NOK ou N/A. Aguarde cópias e anexações em curso. |
| Uma fotografia ou um vídeo foi recusado | Leia o motivo. Verifique o formato, o tamanho e a duração. Para uma fotografia incompleta, selecione novamente o original. Experimente JPG/PNG para imagens ou MP4/3GP para vídeos. Confirme os restantes ficheiros aceites. |
| A evidência está na lista mas não abre | O original pode não estar no dispositivo. Ligue-se à rede e descarregue a evidência ou todas as evidências do relatório. |
| O ficheiro não aparece no seletor | Confirme a pasta e o filtro de formato. Para imagens, prefira JPG/PNG. Certifique-se de que o ficheiro está disponível no computador. |
| Assinar está desativado | Preencha primeiro o nome em FIN.02 e confirme que o relatório pode ser editado. Se alterar o nome, registe a assinatura novamente. |
| Existe um conflito ou o proprietário mudou | Compare o trabalho local com o servidor. Preserve uma cópia independente antes de escolher uma resolução que substitua dados locais. Peça ajuda ao administrador se o relatório passou para outro técnico. |
| Surge um erro de leitura ou gravação local | Mantenha a app e os seus dados. Não apague ficheiros nem reinstale para tentar reparar. Envie a mensagem e a identificação do relatório ao suporte. |

**Pedido de suporte:** indique a versão da app, o sistema operativo, o contrato, o ID do carregador/relatório, a hora e a mensagem apresentada. Envie uma captura do erro quando possível, evitando palavras-passe e dados desnecessários.

A eliminação permanente de um relatório no servidor não é revertida por uma cópia antiga no dispositivo. As opções de apagar relatórios e substituir versões devem ser utilizadas apenas quando essa é a intenção.

## 14 Referência para o fim da intervenção

### Fotografias obrigatórias no formulário atual

| Grupo | Itens com fotografia obrigatória quando aplicáveis |
| --- | --- |
| SEG | SEG.01 |
| SITE | SITE.02 a SITE.04 |
| QVE | QVE.01 e QVE.04 |
| EST | EST.01, EST.05, EST.13 e EST.16. No comissionamento, também EST.06. |
| MAN | MAN.04 a MAN.10, MAN.13, MAN.14, MAN.16 a MAN.20 e MAN.23 |
| CARG | Cada ensaio CARG.01 de conector. No comissionamento, também CARG.05. |
| FIN | FIN.01 |

N/A dispensa a fotografia, incluindo em **MAN.13 e MAN.14**, mas pode exigir uma observação. Consulte os itens e motivos da secção 9. A revisão aplica as regras do relatório aberto.

### Observações sugeridas ao selecionar N/A

Ao selecionar N/A com a observação vazia, a app sugere os motivos abaixo. Confirme e adapte o texto à situação real. Ao mudar o estado da pergunta, a sugestão automática inalterada é removida. Ao clicar no campo para escrever, apenas o texto sugerido é apagado imediatamente; o campo de observação continua aberto e com o cursor ativo para escrever. Uma observação escrita ou modificada pelo utilizador mantém-se, mesmo que tenha o mesmo texto de uma sugestão. Esta regra aplica-se a todas as perguntas com observações sugeridas, incluindo as sugestões das medições. Depois de dispensar uma sugestão, alterar outra medição mantém o campo vazio se a avaliação e o motivo continuarem iguais. O botão de observação pede confirmação antes de apagar o texto, mesmo quando obrigatório. Nesse caso, o campo fica visível e vazio e impede a conclusão até ser preenchido. Em **QVE.03**, a observação é opcional.

| Item | Sugestão editável |
| --- | --- |
| SITE.02 | Sem sinalização horizontal |
| SITE.03 | Sem sinalética vertical |
| SITE.04 | Sem proteção mecânica |
| QVE.02, QVE.11, QVE.12, MAN.13, MAN.14 e MAN.15 | Não testado devido a veículo em carga |
| QVE.03 | Botoneira sem dupla sinalização |
| QVE.09 | Apertos não verificados devido a veículo em carga |
| QVE.10 | QVE sem sinalética |
| MAN.16 a MAN.19 | Não realizado |
| MAN.22 | Apertos não verificados devido a veículo em carga |
| Cada ensaio CARG.01 de conector | Veículo usado não compatível |
| EST.15 | Sem TPM |

### Verificação antes de entregar o relatório

1. Confirme o contrato e a identificação do carregador no relatório.

2. Verifique as leituras, as unidades e as avaliações OK/NOK. Justifique as não conformidades.

3. Abra as fotografias obrigatórias e confirme a legibilidade. Verifique também os vídeos que anexou.

4. Confirme o nome do técnico e a assinatura obrigatória em FIN.02.

5. Execute a revisão, conclua e confirme a sincronização. Se estiver sem rede, mantenha o trabalho neste dispositivo até conseguir enviá-lo.

### Termos usados na app

**Rascunho:** relatório em preparação. **Evidência:** fotografia ou vídeo associado a uma pergunta. **Sincronizar:** trocar alterações com o servidor. **Offline:** utilizar os dados presentes no dispositivo sem ligação. **Conflito:** situação em que as versões ou as permissões exigem uma decisão antes de prosseguir.

Mantenha o dispositivo protegido e partilhe os relatórios apenas pelos canais da Lem. Para contas, acessos, correções de propriedade ou recuperação de dados, contacte o administrador ou o suporte responsável pela instalação.

## 15 Referência completa dos campos

Esta referência abrange todos os campos do formulário atual. A secção 5 detalha o formato das medições; a secção 14 apresenta os motivos sugeridos para N/A. Os códigos e o número de ensaios de carga dependem dos conectores do carregador.

**Regras comuns:** todos os campos exigem resposta, exceto as observações gerais indicadas como opcionais. NOK, como resposta ou avaliação, exige observação. A coluna Requisitos indica se N/A também exige observação e se é necessária fotografia. Um vídeo não substitui uma fotografia obrigatória. N/A dispensa a fotografia. As regras do relatório aberto prevalecem em relatórios antigos.


### SEG - Segurança

| Campo e verificação | Como preencher | Requisitos |
| --- | --- | --- |
| **SEG.01** — Área delimitada de segurança. | Selecione OK, NOK ou N/A. | N/A: observação obrigatória. Fotografia obrigatória quando aplicável. |
| **SEG.02** — Tem os EPIs necessários para realizar o serviço? | Selecione OK, NOK ou N/A. | N/A: observação obrigatória. Sem anexos de fotografia ou vídeo. Campo abre quando obrigatório, sem botão. |
| **SEG.03** — Os EPIs estão em bom estado e dentro da validade? | Selecione OK, NOK ou N/A. | N/A: observação opcional. Sem anexos de fotografia ou vídeo. Campo abre quando obrigatório, sem botão. |
| **SEG.04** — Tem ferramentas manuais isoladas, multímetro e analisador de multifunções? | Selecione OK, NOK ou N/A. | N/A: observação obrigatória. Sem anexos de fotografia ou vídeo. Campo abre quando obrigatório, sem botão. |
| **SEG.05** — Tem os elementos para aplicar o procedimento Lockout/Tagout? | Selecione OK, NOK ou N/A. | N/A: observação opcional. Sem anexos de fotografia ou vídeo. Campo abre quando obrigatório, sem botão. |
| **SEG.06** — Tem condições de trabalho adequadas para realizar o serviço em segurança (chuva, vento, visibilidade, etc...)? | Selecione OK, NOK ou N/A. | N/A: observação opcional. Sem anexos de fotografia ou vídeo. Campo abre quando obrigatório, sem botão. |
| **SEG.07** — Observações gerais de segurança | Observações, fotografias e vídeos opcionais. Pode ficar vazio. | Sem OK/NOK/N/A. |


### SITE - Posto de carregamento

| Campo e verificação | Como preencher | Requisitos |
| --- | --- | --- |
| **SITE.01** — Verifique a limpeza geral do posto de carregamento | Selecione OK, NOK ou N/A. | N/A: observação opcional. Fotografia opcional. |
| **SITE.02** — Verifique o estado da pintura / sinalização horizontal | Selecione OK, NOK ou N/A. | N/A: observação obrigatória. Fotografia obrigatória quando aplicável. |
| **SITE.03** — Verifique o estado da sinalética vertical (carregamento VE e números de lugares) | Selecione OK, NOK ou N/A. | N/A: observação obrigatória. Fotografia obrigatória quando aplicável. |
| **SITE.04** — Verifique o estado da proteção mecânica (apertos, retrorrefletores, estado geral) | Selecione OK, NOK ou N/A. | N/A: observação obrigatória. Fotografia obrigatória quando aplicável. |
| **SITE.05** — Verifique possíveis sinais de vandalismo (cabos cortados, fechadura forçada, carregador danificado, etc.) | Selecione OK, NOK ou N/A. | N/A: observação opcional. Fotografia opcional. |
| **SITE.06** — Observações gerais do local | Observações, fotografias e vídeos opcionais. Pode ficar vazio. | Sem OK/NOK/N/A. |


### QVE - QVE e Botoneira

| Campo e verificação | Como preencher | Requisitos |
| --- | --- | --- |
| **QVE.01** — Botoneira de emergência - Verifique integridade | Selecione OK, NOK ou N/A. | N/A: observação opcional. Fotografia obrigatória quando aplicável. |
| **QVE.02** — Botoneira de emergência - Verifique o correto funcionamento | Selecione OK, NOK ou N/A. | N/A: observação obrigatória. Fotografia opcional. |
| **QVE.03** — Botoneira de emergência - Verifique a dupla sinalização | Selecione OK, NOK ou N/A. | N/A: observação opcional. Fotografia opcional. |
| **QVE.04** — QVE - Fotografias (QVE aberto sem espelhos) | Selecione OK, NOK ou N/A. | N/A: observação obrigatória. Fotografia obrigatória quando aplicável. |
| **QVE.05** — QVE - Revisão do grau de proteção IP (isolamento, fechaduras, etc.) | Selecione OK, NOK ou N/A. | N/A: observação opcional. Fotografia opcional. |
| **QVE.06** — QVE - Verifique a inexistência de condensação ou água no interior | Selecione OK, NOK ou N/A. | N/A: observação opcional. Fotografia opcional. |
| **QVE.07** — QVE - Verifique a inexistência de sinais de sobreaquecimento no interior | Selecione OK, NOK ou N/A. | N/A: observação opcional. Fotografia opcional. |
| **QVE.08** — QVE - Verifique a limpeza interna e externa | Selecione OK, NOK ou N/A. | N/A: observação opcional. Fotografia opcional. |
| **QVE.09** — QVE - Verifique apertos | Selecione OK, NOK ou N/A. | N/A: observação obrigatória. Fotografia opcional. |
| **QVE.10** — QVE - Verifique sinalética QVE (quadro elétrico e corte geral) | Selecione OK, NOK ou N/A. | N/A: observação obrigatória. Fotografia opcional. |
| **QVE.11** — Teste o correto funcionamento do interruptor geral | Selecione OK, NOK ou N/A. | N/A: observação obrigatória. Fotografia opcional. |
| **QVE.12** — Teste o correto funcionamento do(s) disjuntor(es) | Selecione OK, NOK ou N/A. | N/A: observação obrigatória. Fotografia opcional. |
| **QVE.13** — Verifique que o esquema unifilar está presente no QVE | Selecione OK, NOK ou N/A. | N/A: observação opcional. Fotografia opcional. |
| **QVE.14** — QVE - Observações gerais | Observações, fotografias e vídeos opcionais. Pode ficar vazio. | Sem OK/NOK/N/A. |


### EST - Estado Geral — EST.01 a EST.09

| Campo e verificação | Como preencher | Requisitos |
| --- | --- | --- |
| **EST.01** — Fotografias do interior e exterior do carregador e sua limpeza antes da tarefa executada (visualizar todos os componentes internos e externos) | Selecione OK, NOK ou N/A. | N/A: observação obrigatória. Fotografia obrigatória quando aplicável. |
| **EST.02** — Indique o fabricante do carregador | Escreva o fabricante. | Texto obrigatório. Fotografias e vídeos opcionais. |
| **EST.03** — Indique o modelo completo do carregador | Escreva o modelo completo. | Texto obrigatório. Fotografias e vídeos opcionais. |
| **EST.04** — Indique o(s) número(s) de série do carregador (e dispensers, caso aplicável) | Registe os números de série do carregador e dos dispensers aplicáveis. | Texto obrigatório. Fotografias e vídeos opcionais. |
| **EST.05** — Fotografia da chapa de características | Selecione OK, NOK ou N/A. | N/A: observação opcional. Fotografia obrigatória quando aplicável. |
| **EST.06** (só comissionamento) — Verifique o ID da estação | Selecione OK, NOK ou N/A. | N/A: observação opcional. Fotografia obrigatória quando aplicável. |
| **EST.07** — Revisão do grau de proteção IP (bucins de cabos de borracha ou espuma em boas condições?) | Selecione OK, NOK ou N/A. | N/A: observação opcional. Fotografia opcional. |
| **EST.08** — Verifique a inexistência de condensação ou água no ecrã ou interior do carregador | Selecione OK, NOK ou N/A. | N/A: observação opcional. Fotografia opcional. |
| **EST.09** — Verifique a inexistência de sinais de sobreaquecimento no interior do carregador; utilizar termografia para melhor despiste | Selecione OK, NOK ou N/A. | N/A: observação opcional. Fotografia opcional. |


### EST - Estado Geral — EST.11 a EST.18

| Campo e verificação | Como preencher | Requisitos |
| --- | --- | --- |
| **EST.11** — Verifique o estado dos vinis de decoração | Selecione OK, NOK ou N/A. | N/A: observação opcional. Fotografia opcional. |
| **EST.12** — Verifique o estado físico dos componentes do carregador (conectores, suportes, ecrã, etc.) | Selecione OK, NOK ou N/A. | N/A: observação opcional. Fotografia opcional. |
| **EST.13** — Verifique se o tarifário está visível e em boas condições | Selecione OK, NOK ou N/A. | N/A: observação opcional. Fotografia obrigatória quando aplicável. |
| **EST.14** — Verifique se o ecrã funciona corretamente | Selecione OK, NOK ou N/A. | N/A: observação opcional. Fotografia opcional. |
| **EST.15** — Verifique se o terminal de pagamento (TPM) está instalado e em boas condições | Selecione OK, NOK ou N/A. | N/A: observação obrigatória com a sugestão «Sem TPM». Fotografia opcional. |
| **EST.16** — Verifique se os autocolantes da DGEG estão visíveis e em boas condições | Selecione OK, NOK ou N/A. | N/A: observação obrigatória. Fotografia obrigatória quando aplicável. |
| **EST.17** — Verifique se todo o hardware da estação de carregamento está a funcionar corretamente | Selecione OK, NOK ou N/A. | N/A: observação obrigatória. Fotografia opcional. |
| **EST.18** — Observações gerais do equipamento | Observações, fotografias e vídeos opcionais. Pode ficar vazio. | Sem OK/NOK/N/A. |


### MAN - Manutenção — MAN.01 a MAN.10

| Campo e verificação | Como preencher | Requisitos |
| --- | --- | --- |
| **MAN.01** — Atualize o software da estação de carregamento (indicar a versão ou NA) | Indique a versão de software ou NA. | Texto obrigatório. Fotografias e vídeos opcionais. |
| **MAN.02** — Limpeza dos módulos de potência | Selecione OK, NOK ou N/A. | N/A: observação opcional. Fotografia opcional. |
| **MAN.03** — Material utilizado | Liste o material utilizado ou indique que não utilizou material. | Texto obrigatório. Fotografias e vídeos opcionais. |
| **MAN.04** — Medir valor de tensão L1 - L2 (360-440 V) e registar foto | Introduza a tensão em V ou N/A. Consulte o formato na secção 5. | N/A: observação opcional. Fotografia obrigatória quando aplicável. |
| **MAN.05** — Medir valor de tensão L1 - L3 (360-440 V) e registar foto | Introduza a tensão em V ou N/A. Consulte o formato na secção 5. | N/A: observação opcional. Fotografia obrigatória quando aplicável. |
| **MAN.06** — Medir valor de tensão L2 - L3 (360-440 V) e registar foto | Introduza a tensão em V ou N/A. Consulte o formato na secção 5. | N/A: observação opcional. Fotografia obrigatória quando aplicável. |
| **MAN.07** — Medir valor de tensão N - L1 (207-253 V) e registar foto | Introduza a tensão em V ou N/A. Consulte o formato na secção 5. | N/A: observação opcional. Fotografia obrigatória quando aplicável. |
| **MAN.08** — Medir valor de tensão N - L2 (207-253 V) e registar foto | Introduza a tensão em V ou N/A. Consulte o formato na secção 5. | N/A: observação opcional. Fotografia obrigatória quando aplicável. |
| **MAN.09** — Medir valor de tensão N - L3 (207-253 V) e registar foto | Introduza a tensão em V ou N/A. Consulte o formato na secção 5. | N/A: observação opcional. Fotografia obrigatória quando aplicável. |
| **MAN.10** — Medir valor de tensão N - T (<50 V) e registar foto | Introduza a tensão em V ou N/A. Consulte o formato na secção 5. | N/A: observação opcional. Fotografia obrigatória quando aplicável. |


### MAN - Manutenção — MAN.11 a MAN.15

| Campo e verificação | Como preencher | Requisitos |
| --- | --- | --- |
| **MAN.11** — Proteção diferencial QVE e Carregador - Indicar a intensidade de disparo configurada | Introduza o calibre em mA, de 1 a 999999, sem decimais, ou N/A. | Texto obrigatório. Fotografias e vídeos opcionais. |
| **MAN.12** — Proteção diferencial QVE e Carregador - Indicar o tempo de disparo configurado | Escolha I ou S. Vazio ou zero indica Instantâneo. Para um atraso personalizado, registe até 6 algarismos em ms. Pode indicar NA. | Fotografia opcional. |
| **MAN.13** — Proteção diferencial QVE e Carregador - Indique o valor da intensidade de disparo com testador | Registe a intensidade em mA, até 6 algarismos e sem decimais, ou N/A. Avaliação calculada com MAN.11. | N/A: observação obrigatória. Fotografia obrigatória quando aplicável. |
| **MAN.14** — Proteção diferencial QVE e Carregador - Indicar o tempo de disparo com testador | Registe o tempo em ms. Intervalos OK inclusivos: instantâneo 0–300, seletivo 130–500. Com atraso personalizado, confirme ou altere a sugestão. | OK e NOK exigem fotografia. NOK e N/A exigem observação. A fotografia é opcional em N/A. |
| **MAN.15** — Proteção diferencial QVE e Carregador - Teste manual do dispositivo | Selecione OK, NOK ou N/A. | N/A: observação obrigatória. Fotografia opcional. |

### MAN - Manutenção — MAN.16 a MAN.24

| Campo e verificação | Como preencher | Requisitos |
| --- | --- | --- |
| **MAN.16** — Teste de isolamento: Terra - L1 (>500 MΩ) | Registe o isolamento (por exemplo, >500 MΩ ou OL) ou N/A. Avaliação OK/NOK separada. | N/A: observação obrigatória. Fotografia obrigatória para OK e NOK; dispensada em N/A. |
| **MAN.17** — Teste de isolamento: Terra - L2 (>500 MΩ) | Registe o isolamento (por exemplo, >500 MΩ ou OL) ou N/A. Avaliação OK/NOK separada. | N/A: observação obrigatória. Fotografia obrigatória para OK e NOK; dispensada em N/A. |
| **MAN.18** — Teste de isolamento: Terra - L3 (>500 MΩ) | Registe o isolamento (por exemplo, >500 MΩ ou OL) ou N/A. Avaliação OK/NOK separada. | N/A: observação obrigatória. Fotografia obrigatória para OK e NOK; dispensada em N/A. |
| **MAN.19** — Teste de isolamento: Terra - N (>500 MΩ) | Registe o isolamento (por exemplo, >500 MΩ ou OL) ou N/A. Avaliação OK/NOK separada. | N/A: observação obrigatória. Fotografia obrigatória para OK e NOK; dispensada em N/A. |
| **MAN.20** — Valor da resistência da terra | Registe a resistência em Ω ou N/A. O valor mostra NA em N/A. Avaliação calculada com MAN.11 e o critério de 50 V. | N/A: observação obrigatória. Fotografia obrigatória para OK e NOK; dispensada em N/A. |
| **MAN.21** — Verifique o estado dos filtros | Selecione OK, NOK ou N/A. | N/A: observação opcional. Fotografia opcional. |
| **MAN.22** — Verifique todos os apertos do carregador (fontes de alimentação, disjuntores diferenciais, disjuntores, contadores, placas de hardware, etc.) | Selecione OK, NOK ou N/A. | N/A: observação obrigatória. Fotografia opcional. |
| **MAN.23** — Fotografias do interior e exterior do carregador e sua limpeza depois da tarefa executada (visualizar todos os componentes internos e externos) | Selecione OK, NOK ou N/A. | Fotografia obrigatória quando aplicável; N/A exige observação. |
| **MAN.24** — Observações gerais da manutenção | Observações, fotografias e vídeos opcionais. Pode ficar vazio. | Sem OK/NOK/N/A. |


### CARG - Testes de Carga

No grupo **CARG**, existe um ensaio **CARG.01.xx** por conector, mesmo quando vários conectores são do mesmo tipo. Os conectores de tipo 2 são apresentados como **AC Type 2**, incluindo carregadores importados anteriormente. O catálogo e a importação Excel também aceitam **MastHood**. Confirme a identificação do conector e registe o resultado e a fotografia na pergunta correspondente. Se escolher **N/A**, indique o motivo nas observações.

| Campo e verificação | Como preencher | Requisitos |
| --- | --- | --- |
| **CARG.01.xx** — Teste de carga de cada conector apresentado no relatório | Selecione OK, NOK ou N/A. | N/A: observação obrigatória. Fotografia obrigatória quando aplicável. |
| **CARG.04** — Verificar funcionamento do leitor RFID | Selecione OK, NOK ou N/A. | N/A: observação opcional. Fotografia opcional. |
| **CARG.05** (só comissionamento) — Verifique o correto funcionamento dos meters no carregador - tire fotografias | Selecione OK, NOK ou N/A. | N/A: observação obrigatória. Fotografia obrigatória quando aplicável. |
| **CARG.06** — Verifique o funcionamento das luzes e ventiladores | Selecione OK, NOK ou N/A. | N/A: observação opcional. Fotografia opcional. |
| **CARG.07** — Observações gerais dos ensaios de carregamento | Observações, fotografias e vídeos opcionais. Pode ficar vazio. | Sem OK/NOK/N/A. |


### FIN - Informações Gerais e Final

| Campo e verificação | Como preencher | Requisitos |
| --- | --- | --- |
| **FIN.01** — Fotografia da Estação de Carregamento após intervenção | Selecione OK, NOK ou N/A. | N/A: observação opcional. Fotografia obrigatória quando aplicável. |
| **FIN.02** — Nome e assinatura do técnico | Preencha o nome do técnico. Use o controlo próprio para assinar (secção 7). | Nome e assinatura obrigatórios para fechar. Observação opcional. Assine no controlo próprio, sem anexos gerais de fotografia ou vídeo. |
| **FIN.03** — Observações gerais finais | Observações, fotografias e vídeos opcionais. Pode ficar vazio. | Sem OK/NOK/N/A. |

## 16 Referências para o critério elétrico

**RTIEBT, Portaria n.º 949-A/2006, texto consolidado, secção 413.1.4.2:** [Texto consolidado](https://diariodarepublica.pt/dr/legislacao-consolidada/portaria/2006-70055500)

**Portaria n.º 252/2015, que acrescenta a secção 722 sobre alimentação de veículos elétricos:** [Diploma](https://diariodarepublica.pt/dr/detalhe/portaria/252-2015-70055493)

**Guia Técnico das Instalações Elétricas para Alimentação de Veículos Elétricos, CTE64, edição 3 (2023), secção 5.3.2, página 28:** [Guia técnico em PDF](https://www.iep.pt/wp-content/uploads/2023/10/Guia-VE-Ed.3-2023.pdf)
