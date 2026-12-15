// SPDX-License-Identifier: GPL-3.0-only
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Dialogs

ScrollView {
    id: page
    required property var controller
    signal openReport(string target, string report)
    signal manageIds(string contractId, string name)
    signal deleteJob(string jobId, string reference)
    signal recoverJobs(string kind)
    signal openOrder(string id)
    signal openNotes(string id, string externalId)
    signal leavePage()
    property string origin: ""
    property string contractId: ""
    property string contractTitle: ""
    property var editingContract: null
    property string kind: "corrective"
    property string mode: "list"
    property string selectedId: ""
    readonly property string newRequest: corrective ? "Nova corretiva" : "Novo comissionamento"
    readonly property bool fromMenu: origin === "menu"
    property var station: null
    property var coverage: []
    property bool coverageReady: false
    property string requestId: ""
    property bool saving: false
    property string message: ""
    property url workbook
    readonly property string owner: controller.user.id || ""
    readonly property bool admin: controller.user.role === "admin"
    readonly property bool corrective: kind === "corrective"
    readonly property var jobs: (controller.interventions || []).filter(j => j.kind === kind &&
        (!contractId || (j.contract && j.contract.id === contractId)) &&
        (origin !== "pcves" || (station && j.station_id === station.id)))
                                 .sort((a, b) => b.reference.localeCompare(a.reference))
    readonly property var job: jobs.find(j => j.id === selectedId) || null
    readonly property var team: [{id: "", name: "Sem atribuição individual"}].concat(
        (controller.users || []).filter(u => u.role === "tech"))
    readonly property var order: orderForJob(job)
    readonly property var plannedReports: {
        const drafts = controller.localOrderDrafts || {}
        const reports = {}
        // Only a pending visit can supply the current request's draft.
        for (const order of controller.workOrders || []) {
            if (order.cancelled_at) continue
            for (const item of order.items)
                if (item.state === "pending" && drafts[item.id]) reports[item.target] = drafts[item.id]
        }
        return reports
    }
    readonly property string heading: mode === "contracts" ? "Contratos de corretivas" :
        mode === "import" ? (editingContract ? "Editar contrato de corretivas" : "Criar contrato de corretivas") :
        mode === "pick" ? "Escolher PCVE" :
        mode === "create" ? newRequest :
        mode === "detail" && job ? job.reference : (corrective ? "Corretivas" : "Comissionamentos")
    clip: true
    contentWidth: availableWidth
    onModeChanged: {
        contentItem.contentY = 0
        if (mode === "detail") {
            share.technicianId = share.assignedId
            if (admin && controller.authenticated) controller.loadUsers()
        }
    }
    onJobChanged: {
        if (mode === "saved" && job) mode = "detail"
        if (mode === "detail" && !job) mode = "list"
    }
    onOwnerChanged: {
        resetList(kind)
        coverage = []
    }

    function orderForJob(currentJob) {
        if (!currentJob) return null
        const orders = (controller.workOrders || []).filter(order => !order.cancelled_at)
        const belongs = item => item.target === currentJob.id
        const pending = orders.find(order => order.items.some(item => belongs(item) && item.state === "pending"))
        if (pending || !currentJob.order_only) return pending || null
        const result = orders.find(order => order.items.some(item => belongs(item) && item.state === "closed"
            && item.report_id === currentJob.report_id))
        return result || orders.find(order => order.items.some(item => belongs(item) && item.state !== "cancelled")) || null
    }

    function list(type) {
        resetList(type)
        if (controller.authenticated) controller.refresh()
    }
    function resetList(type) {
        kind = type
        origin = ""
        contractId = ""
        contractTitle = ""
        station = null
        editingContract = null
        requestId = ""
        saving = false
        selectedId = ""
        mode = "list"
        message = ""
        if (filter) filter.clear()
        if (stationSearch) stationSearch.clear()
        if (contentItem) contentItem.contentY = 0
    }
    function back() {
        if (saving) return
        if (mode === "list" || mode === "contracts") { leavePage(); return }
        message = ""
        if (mode === "create" && fromMenu) {
            station = null
            mode = "pick"
            return
        }
        mode = mode === "import" ? "contracts" : "list"
        if (mode === "contracts") controller.loadCorrectiveContracts("")
    }
    function chooseStation() {
        stationSearch.clear()
        mode = "pick"
        if (controller.authenticated) controller.refreshStations()
    }
    function localReport(record) {
        if (!record) return null
        const draft = plannedReports[record.id] || (controller.localOrderDrafts || {})[record.id]
        return draft && (!record.report_id || record.report_id === draft.id) ? draft : null
    }
    function jobStatus(record) {
        if (record.status === "closed") return "Relatório fechado"
        const draft = localReport(record)
        if (draft && draft.closed) return draft.synced ? "Relatório fechado" : "Fechado · por sincronizar"
        if (draft && !draft.synced) return "Rascunho · por sincronizar"
        if (draft || record.report_id) return "Rascunho"
        return "Por fazer"
    }
    function begin(row) {
        Qt.inputMethod.hide()
        station = row
        mode = "create"
        requestId = controller.newOrderId()
        coverageReady = !corrective || !admin
        coverage = []
        notes.clear()
        assignee.technicianId = ""
        message = ""
        if (admin) controller.loadUsers()
        if (corrective && admin) controller.loadCorrectiveContracts(row.id)
    }
    function startImport(record) {
        editingContract = record || null
        mode = "import"
        requestId = record ? record.id : controller.newOrderId()
        company.text = record ? record.company : ""
        const prefix = record ? record.start.slice(0, 4) + "_" + record.company + "_" : ""
        contractName.text = record ? record.name.slice(prefix.length) : ""
        start.text = record ? record.start : controller.planningDay || Qt.formatDate(new Date(), "yyyy-MM-dd")
        end.text = record ? record.end : start.text
        workbook = ""
        currentOperator.clear()
        message = ""
    }
    function submit() {
        const body = {kind: kind, station_id: station.id}
        if (corrective) body.contract_id = null
        if (admin) {
            body.technician = assignee.technicianId || null
            if (corrective) {
                body.notes = notes.text
                body.contract_id = (coverage[contractChoice.currentIndex] || {}).id || null
            }
        }
        saving = true
        controller.createIntervention(requestId, body)
    }
    function dateRange(c) { return c.start + " a " + c.end }
    Connections {
        target: page.controller
        ignoreUnknownSignals: true
        function onCorrectiveContractsReceived(sid, contracts, error) {
            if ((page.mode === "create" && page.station && sid === page.station.id) ||
                (page.mode === "contracts" && !sid)) {
                page.coverage = contracts
                page.coverageReady = !error
                if (error) page.message = error
                contractChoice.currentIndex = contracts.length
            }
        }
        function onContractDetailsSaved(id, ok, text) {
            if (page.mode !== "import" || !page.editingContract || id !== page.requestId) return
            page.saving = false
            page.message = text
            if (ok) {
                page.mode = "contracts"
                page.controller.loadCorrectiveContracts("")
            }
        }
        function onInterventionSaved(id, ok, text) {
            if (id !== page.requestId) return
            page.saving = false
            page.message = text
            if (!ok) return
            if (page.mode === "import") {
                page.mode = "contracts"
                page.controller.loadCorrectiveContracts("")
            } else if (page.mode === "create") {
                page.selectedId = id
                page.mode = page.job ? "detail" : "saved"
            }
        }
    }
    FileDialog {
        id: picker
        title: "Selecionar a folha de IDs"
        nameFilters: ["Folhas Excel (*.xlsx)"]
        onAccepted: page.workbook = selectedFile
    }
    component TechnicianChoice: ComboBox {
        // The users list can arrive after the job or change order on refresh.
        // Only a deliberate choice of the empty ID can remove an assignment.
        property string technicianId: ""
        readonly property bool available: currentIndex >= 0 && currentValue === technicianId
        visible: page.admin
        enabled: !page.controller.busy && !page.saving
        implicitHeight: 48
        Layout.fillWidth: true
        model: page.team
        textRole: "name"
        valueRole: "id"
        currentValue: technicianId
        displayText: available ? currentText : "Técnico indisponível na lista"
        onActivated: index => technicianId = valueAt(index)
    }
    component Line: Label {
        Layout.fillWidth: true
        wrapMode: Text.Wrap
        textFormat: Text.PlainText
    }
    component Entry: TextField {
        Layout.fillWidth: true
        implicitHeight: 48
        Accessible.name: placeholderText
        Layout.minimumWidth: 0
        selectByMouse: true
        onAccepted: Qt.inputMethod.hide()
    }
    ColumnLayout {
        width: page.availableWidth
        spacing: 8
        RowLayout {
            Layout.fillWidth: true
            Line { text: page.heading; font.pixelSize: 22; font.bold: true }
            TaskButton {
                text: "Voltar"
                objectName: "jobsBack"
                Layout.fillWidth: false
                enabled: !page.saving
                onClicked: page.back()
            }
        }
        Line { visible: !!page.message; text: page.message; color: "#245162" }
        TaskButton {
            visible: page.mode === "saved"
            enabled: page.controller.authenticated && !page.controller.refreshing && !page.controller.busy
            text: page.controller.refreshing ? "A carregar o detalhe…" : "Atualizar detalhe"
            onClicked: page.controller.refresh()
        }
        ColumnLayout {
            visible: page.mode === "list"
            Layout.fillWidth: true
            Line { visible: page.origin === "pcves"; text: (page.station || {}).external_id || ""; font.bold: true }
            Line { visible: !!page.contractTitle; text: page.contractTitle; font.bold: true }
            TaskButton {
                objectName: "newIntervention"
                visible: page.origin === "pcves" || page.fromMenu
                primary: true
                enabled: page.controller.authenticated && !page.saving
                text: page.newRequest
                onClicked: page.fromMenu ? page.chooseStation() : page.begin(page.station)
            }
            Line {
                visible: !page.controller.authenticated
                text: "Pode consultar os dados locais. Inicie sessão para criar ou atualizar pedidos."
                color: "#52616a"
            }
            Entry {
                id: filter
                objectName: "jobSearch"
                placeholderText: "ID, referência ou contrato"
                visible: page.jobs.length > 0 || text.length > 0
            }
            id: listing
            readonly property var matches: page.jobs.filter(j =>
                (j.external_id + " " + j.reference + " " + (j.contract || {}).name).toLowerCase().includes(filter.text.trim().toLowerCase()))
            Line {
                visible: !!page.jobs.length
                text: "Pedidos encontrados · " + listing.matches.length
                color: "#006979"
                font.bold: true
            }
            Line {
                visible: !listing.matches.length
                text: filter.text.trim() ? "Nenhum pedido corresponde à pesquisa." :
                      page.controller.refreshing ? "A atualizar os pedidos…" :
                      page.corrective ? "Sem corretivas para mostrar." : "Sem comissionamentos para mostrar."
            }
            Repeater {
                model: page.mode === "list" ? listing.matches.slice(0, 80) : []
                TaskRow {
                    required property var modelData
                    objectName: "job_" + modelData.id
                    text: modelData.reference + " · " + modelData.external_id
                    description: (modelData.contract || {}).name || (modelData.details || {}).address || ""
                    status: page.jobStatus(modelData) + (modelData.order_only ? " · Ordem de trabalho" : "")
                    statusColor: modelData.status === "closed" ? "#256b48" : "#006979"
                    onClicked: {
                        Qt.inputMethod.hide()
                        page.selectedId = modelData.id
                        page.message = ""
                        // Switching mode removes this delegate immediately.
                        page.mode = "detail"
                    }
                }
            }
            Line { visible: listing.matches.length > 80; text: "Refine a pesquisa para ver as restantes intervenções." }
            TaskButton { text: "Atualizar"; enabled: page.controller.authenticated; onClicked: page.controller.refresh() }
            TaskButton {
                visible: page.admin
                subtle: true
                enabled: page.controller.authenticated && !page.controller.busy
                text: "Recuperar pedidos apagados"
                onClicked: page.recoverJobs(page.kind)
            }
        }
        ColumnLayout {
            id: pickerList
            visible: page.mode === "pick"
            Layout.fillWidth: true
            readonly property string query: stationSearch.text.trim().toLowerCase()
            readonly property var matches: page.mode !== "pick" ? [] : (page.controller.stations || []).filter(row =>
                [row.external_id, (row.details || {}).address, (row.details || {}).serial]
                    .join(" ").toLowerCase().includes(query))
            Line {
                text: page.newRequest + " · Selecione o posto de carregamento."
                color: "#006979"
                font.bold: true
            }
            Entry {
                id: stationSearch
                objectName: "jobStationSearch"
                placeholderText: "ID, morada ou n.º de série"
            }
            Line {
                visible: !pickerList.matches.length
                text: page.controller.stationCatalogueLoading ? "A atualizar os PCVEs…" :
                      page.controller.stationCatalogueMessage || (pickerList.query ? "Não foi encontrado esse PCVE." : "Sem PCVEs disponíveis.")
            }
            Repeater {
                model: pickerList.matches.slice(0, 40)
                TaskRow {
                    required property var modelData
                    objectName: "chooseStation_" + modelData.id
                    text: modelData.external_id
                    description: [(modelData.details || {}).address, (modelData.details || {}).serial].filter(Boolean).join(" · ")
                    enabled: page.controller.authenticated && !page.saving
                    onClicked: page.begin(modelData)
                }
            }
            Line { visible: pickerList.matches.length > 40; text: "Refine a pesquisa para ver os restantes PCVEs." }
            TaskButton {
                text: "Atualizar PCVEs"
                enabled: page.controller.authenticated && !page.controller.stationCatalogueLoading
                onClicked: page.controller.refreshStations()
            }
        }
        ColumnLayout {
            visible: page.mode === "create"
            Layout.fillWidth: true
            Line { text: "PCVE · " + ((page.station || {}).external_id || ""); font.bold: true; color: "#006979" }
            Line { text: ((page.station || {}).details || {}).address || ""; visible: !!text }
            Line { visible: !page.admin && !page.corrective; text: "Confirme o PCVE antes de criar o pedido." }
            Line { visible: page.corrective; text: page.admin ? "Contrato aplicável" : "Corretiva fora de contrato" }
            ComboBox {
                id: contractChoice
                Layout.fillWidth: true
                implicitHeight: 48
                visible: page.corrective && page.admin
                enabled: page.coverageReady && !page.saving
                Accessible.name: "Contrato aplicável"
                model: page.coverage.map(c => c.name).concat(["Sem contrato"])
            }
            Line { visible: page.corrective && !!page.coverage[contractChoice.currentIndex]; text: visible ? page.dateRange(page.coverage[contractChoice.currentIndex]) : "" }
            TaskButton { text: "Recarregar contratos"; visible: page.corrective && !page.coverageReady; onClicked: page.controller.loadCorrectiveContracts(page.station.id) }
            Line { visible: page.admin; text: "Técnico responsável"; font.bold: true; Layout.topMargin: 8 }
            TechnicianChoice { id: assignee; objectName: "newTechnician"; Accessible.name: "Técnico" }
            Line { visible: page.corrective && page.admin; text: "Notas para o técnico" }
            TextArea { id: notes; visible: page.corrective && page.admin; Layout.fillWidth: true; placeholderText: "Instruções para esta corretiva"; wrapMode: TextEdit.Wrap; selectByMouse: true }
            TaskButton {
                primary: true
                objectName: "createIntervention"
                text: page.corrective ? "Criar corretiva" : "Criar comissionamento"
                enabled: page.coverageReady && !page.saving && page.controller.authenticated &&
                         (!page.admin || assignee.available) && notes.length <= 32767
                onClicked: page.submit()
            }
        }
        ColumnLayout {
            visible: page.mode === "detail" && !!page.job
            Layout.fillWidth: true
            Line { text: (page.job || {}).external_id || ""; font.bold: true }
            Line {
                text: page.job ? (page.corrective ? "Corretiva" : "Comissionamento") + " · " + page.jobStatus(page.job) : ""
                color: "#006979"
                font.bold: true
            }
            Line { visible: page.corrective; text: ((page.job || {}).contract || {}).name || "Sem contrato" }
            Line { text: (page.job || {}).notes || ""; visible: !!text; padding: 10; background: Rectangle { radius: 8; color: "#e3f4f7" } }
            Line {
                visible: !!page.job && !!page.job.order_only && !page.order
                text: "Este pedido pertence a uma ordem de trabalho. Atualize as ordens para a consultar."
            }
            TaskButton {
                objectName: "openJob"
                primary: true
                readonly property var local: page.localReport(page.job)
                text: page.order ? "Abrir ordem " + page.order.code :
                      (page.job || {}).status === "closed" || (local && local.closed) ? "Abrir relatório" :
                      (page.job || {}).report_id || local ? "Abrir rascunho" : "Abrir ou criar rascunho"
                enabled: !page.controller.busy && !page.saving && (page.order || !(page.job || {}).order_only)
                onClicked: {
                    if (page.order) { page.openOrder(page.order.id); return }
                    const report = page.controller.prepareIntervention(page.selectedId)
                    if (report !== "!") page.openReport(page.selectedId, report)
                }
            }
            TaskButton {
                visible: page.corrective && page.admin
                enabled: !page.controller.busy && !page.saving
                text: "Notas da corretiva"
                onClicked: { page.controller.selectContract(page.selectedId); page.openNotes(page.selectedId, page.job.external_id) }
            }
            Line { visible: page.admin; text: "Técnico responsável"; font.bold: true; Layout.topMargin: 8 }
            TechnicianChoice {
                id: share
                objectName: "assignedTechnician"
                readonly property string assignedId: (page.job || {}).technician || ""
                onAssignedIdChanged: technicianId = assignedId
                Accessible.name: "Partilhar com técnico"
            }
            Line {
                visible: changeAssignee.movesDraft
                text: "O rascunho e as evidências guardadas no servidor passam para o técnico selecionado."
            }
            TaskButton {
                id: changeAssignee
                objectName: "saveAssignment"
                readonly property var technician: share.available ? page.team[share.currentIndex] : null
                readonly property bool changesTechnician: !!page.job && !!technician &&
                    technician.id !== (page.job.technician || "")
                readonly property bool movesDraft: page.admin && changesTechnician && !!technician.id && !!page.job.handoff
                visible: page.admin
                text: movesDraft ? "Transferir atribuição e rascunho" : "Guardar atribuição"
                enabled: page.controller.authenticated && !page.controller.busy && !page.saving && changesTechnician
                onClicked: {
                    const body = {technician: technician.id || null, previous: page.job.technician || null}
                    if (movesDraft) body.handoff = page.job.handoff
                    page.saving = true
                    page.requestId = page.selectedId
                    page.controller.shareIntervention(page.selectedId, body)
                }
            }
            TaskButton {
                visible: page.admin && !!page.job && page.job.status !== "closed"
                enabled: page.controller.authenticated && !page.controller.busy
                destructive: true
                text: "Apagar pedido"
                onClicked: page.deleteJob(page.job.id, page.job.reference)
            }
        }
        ColumnLayout {
            visible: page.mode === "contracts"
            Layout.fillWidth: true
            TaskButton { primary: true; text: "Criar contrato de corretivas"; enabled: page.admin && page.controller.authenticated; onClicked: page.startImport() }
            TaskButton { text: "Atualizar contratos"; enabled: page.admin && page.controller.authenticated; onClicked: page.controller.loadCorrectiveContracts("") }
            Line {
                visible: !page.coverage.length
                text: !page.controller.authenticated ? "Inicie sessão para gerir os contratos de corretivas." :
                      page.coverageReady ? "Sem contratos para mostrar." : page.message ? "" : "A carregar contratos…"
            }
            Repeater {
                model: page.mode === "contracts" ? page.coverage : []
                ColumnLayout {
                    required property var modelData
                    Layout.fillWidth: true
                    Line { text: parent.modelData.name; font.bold: true }
                    Line { text: page.dateRange(parent.modelData) }
                    TaskButton { text: "Modificar contrato"; onClicked: page.startImport(parent.modelData) }
                    TaskButton { text: "Gerir IDs"; onClicked: page.manageIds(parent.modelData.id, parent.modelData.name) }
                }
            }
        }
        ColumnLayout {
            visible: page.mode === "import"
            Layout.fillWidth: true
            Line { text: "Cliente"; font.bold: true }
            Entry { id: company; placeholderText: "Cliente"; maximumLength: 120 }
            Line { text: "Nome do contrato"; font.bold: true }
            Entry { id: contractName; placeholderText: "Nome do contrato"; maximumLength: 115 }
            Line { text: "Início da validade (AAAA-MM-DD)" }
            Entry { id: start; placeholderText: "Data de início"; maximumLength: 10 }
            Line { text: "Fim da validade (AAAA-MM-DD)" }
            Entry { id: end; placeholderText: "Data de fim"; maximumLength: 10 }
            Line { visible: !page.editingContract; text: "Use a folha exportada ou um ID do catálogo por linha na coluna A da primeira folha, sem cabeçalho." }
            Line { visible: !page.editingContract; text: "Operador atual" }
            Entry {
                id: currentOperator
                objectName: "correctiveCurrentOperator"
                visible: !page.editingContract
                placeholderText: "Opcional · todos os IDs"
                Accessible.name: "Operador atual"
                maximumLength: 32767
            }
            Line { visible: !page.editingContract; text: "Se preencher, substitui o operador do Excel em todos os PCVEs importados. A ficha é partilhada entre contratos." }
            TaskButton { text: "Selecionar Excel"; visible: !page.editingContract; onClicked: picker.open() }
            Line { visible: !!page.workbook.toString(); text: page.workbook.toString().split("/").pop() }
            TaskButton {
                primary: true
                text: page.editingContract ? "Guardar alterações" : "Criar contrato"
                enabled: page.controller.authenticated && !page.saving && !!company.text.trim() && !!contractName.text.trim() &&
                         /^\d{4}-\d{2}-\d{2}$/.test(start.text) && /^\d{4}-\d{2}-\d{2}$/.test(end.text) && (!!page.editingContract || !!page.workbook.toString())
                onClicked: {
                    page.saving = true
                    const fields = {company: company.text, name: contractName.text, start: start.text, end: end.text}
                    if (page.editingContract) {
                        fields.previous = page.editingContract
                        page.controller.editContractDetails(page.requestId, true, fields)
                    } else {
                        fields.current_operator = currentOperator.text.trim()
                        page.controller.importCorrectiveContract(page.requestId, fields, page.workbook)
                    }
                }
            }
        }
    }
}
