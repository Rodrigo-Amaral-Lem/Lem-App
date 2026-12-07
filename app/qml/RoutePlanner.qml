// SPDX-License-Identifier: GPL-3.0-only
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

ColumnLayout {
    id: planner
    required property var controller
    signal removed()
    signal discardAndExit()
    spacing: 10
    property var order: ({})
    property var items: []
    property var draft: ({departure: null, steps: []})
    property var places: []
    property var view: ({})
    property var forecast: ({})
    property var calls: ({})
    property bool existing: false
    property bool readOnly: false
    property bool loading: false
    property bool editing: false
    property bool arranging: false
    property bool confirmRemove: false
    property bool confirmLeave: false
    property bool dirty: false
    property string errorText: ""
    property string placesError: ""
    property string edited: ""
    property string insertBefore: ""
    property string moving: ""
    property string placeId: ""
    property bool editPlace: false
    property int epoch: 0
    readonly property bool administrator: controller.user.role === "admin"
    readonly property var steps: draft.steps || []
    readonly property var selection: steps.find(s => s.id === edited) || ({})
    readonly property bool canEdit: administrator && !readOnly && !loading
    readonly property var place: places.find(p => p.id === placeId) || ({})
    readonly property var totals: forecast.totals || ({})
    readonly property bool writable: canEdit && !controller.savingOrder

    component Caption: Label {
        Layout.fillWidth: true
        textFormat: Text.PlainText
        wrapMode: Text.Wrap
        color: "#364c55"
    }
    component Action: Button {
        implicitHeight: 46
        Layout.fillWidth: true
    }
    component Field: TextField {
        implicitHeight: 46
        Layout.fillWidth: true
        selectByMouse: true
    }

    function call(action, data, id) {
        const key = controller.routeRequest(action, id || order.id, data || {})
        if (!key) {
            if (action === "places") placesError = "É necessária uma ligação ao servidor para carregar os locais."
            else errorText = "É necessária uma ligação ao servidor."
            return false
        }
        const next = Object.assign({}, calls)
        next[key] = epoch
        calls = next
        return true
    }
    function openPlan(input, targets, hasRoute, locked) {
        corrections.reset()
        epoch++
        refreshTimer.stop()
        calls = ({})
        order = Object.assign({}, input)
        items = targets.slice()
        existing = hasRoute
        readOnly = locked
        errorText = ""; edited = ""; moving = ""; insertBefore = ""; editPlace = false; confirmRemove = false
        places = []; placesError = ""; view = ({}); forecast = ({}); editing = !hasRoute; arranging = !hasRoute
        const work = targets.filter(t => !t.state || t.state === "pending").map(t =>
                ({kind:"item", id:t.target, minutes:120}))
        draft = {departure:null, steps:[{kind:"start", id:"start", place:null}].concat(work, [{kind:"end", id:"end", place:null}])}
        dirty = false; confirmLeave = false
        loading = hasRoute
        if (hasRoute) refreshView()
        if (administrator && !locked) call("places")
    }
    function refreshView() { loading = call("view") }
    function changed(list, departure) {
        epoch++
        dirty = true
        draft = {steps:list, departure:departure}
        forecast = ({}); errorText = ""; editing = true
        refreshTimer.restart()
    }
    function calculate() {
        if (!visible || !administrator || readOnly || steps.some(s => s.kind !== "item" && !s.place)) return
        call("preview", Object.assign({}, order, {route:draft}))
    }
    function placeName(s) {
        const saved = places.find(p => p.id === s.place)
        const historical = (view.history || {})[s.id]
        const point = historical ? historical.point : saved || (view.points || {})[s.id]
        if (s.kind === "item") {
            const item = items.find(t => t.target === s.id)
            return item ? item.external_id : (point || {}).name || "Intervenção"
        }
        return point ? point.name : "Escolher local"
    }
    function title(s) {
        if (s.kind === "item") {
            const item = items.find(row => row.target === s.id) || {}
            const kind = {preventive:"Preventiva",corrective:"Corretiva",commissioning:"Comissionamento"}[item.kind] || "Intervenção"
            const reference = item.reference || item.contract || ""
            return kind + (reference ? " · " + reference : "") + " · " + placeName(s)
        }
        return ({start:"Partida",end:"Chegada",visit:"Visita",night:"Passagem de dia"})[s.kind] + " · " + placeName(s)
    }
    function forecastProvider() {
        if (forecast.traffic_provider !== undefined) return forecast.traffic_provider
        // Earlier servers omitted the provider for Google. A pending leg
        // between different coordinates used Google even if it rounded to zero.
        const rows = forecast.rows || []
        const coordinate = value => Number(String(value).replace(",", "."))
        for (let i = 1; i < rows.length; i++) {
            const leg = rows[i]
            if (leg.seconds > 0) return "google"
            if (leg.actual && (leg.actual.arrived || leg.actual.departed)) continue
            const from = rows[i - 1].point
            const to = leg.point
            if (!from || !to || (from.id && from.id === to.id && from.revision === to.revision)) continue
            const lat = coordinate(from.latitude), lon = coordinate(from.longitude)
            const nextLat = coordinate(to.latitude), nextLon = coordinate(to.longitude)
            if ([lat, lon, nextLat, nextLon].every(Number.isFinite) && (lat !== nextLat || lon !== nextLon))
                return "google"
        }
        return ""
    }
    function duration(seconds) {
        const minutes = Math.ceil(seconds / 60)
        if (minutes < 60) return minutes + " min"
        const rest = minutes % 60
        return Math.floor(minutes / 60) + " h" + (rest ? " " + rest + " min" : "")
    }
    function wall(stamp) { return stamp ? stamp.slice(0,10) + " · " + stamp.slice(11,16) : "" }
    function dayLabel(day) {
        return day ? day.slice(8,10) + "/" + day.slice(5,7) + "/" + day.slice(0,4) : ""
    }
    function openStep(s, before) {
        edited = s.id; insertBefore = before || ""; moving = ""; editPlace = false; errorText = ""
        stepForm.kind = s.kind
        stepForm.currentPlace = s.place || ""
        minutes.text = String(s.minutes === undefined ? 120 : s.minutes)
        leave.text = s.leave || "08:00"
        departure.text = draft.departure || order.start + "T" + order.start_time
    }
    function saveStep() {
        let s = Object.assign({}, selection, {id:edited, kind:stepForm.kind})
        if (s.kind !== "item") s.place = stepForm.currentPlace
        if (s.kind === "item" || s.kind === "visit") s.minutes = Number(minutes.text)
        if (s.kind === "night") s.leave = leave.text
        const next = steps.slice()
        if (insertBefore) next.splice(next.findIndex(entry => entry.id === insertBefore), 0, s)
        else next[next.findIndex(entry => entry.id === edited)] = s
        const custom = s.kind === "start" && departure.text !== order.start + "T" + order.start_time
        const start = s.kind === "start" ? (custom ? departure.text : null) : draft.departure
        edited = ""; insertBefore = ""; changed(next, start)
    }
    function moveBefore(id) {
        const s = steps.find(row => row.id === moving)
        const next = steps.filter(row => row.id !== moving)
        next.splice(next.findIndex(row => row.id === id), 0, s)
        moving = ""; changed(next, draft.departure)
    }
    function openPlace(p) {
        placeId = p ? p.id : ""
        nameInput.text = p ? p.name : ""; address.text = p ? p.address : ""
        lat.text = p ? String(p.latitude) : ""; lng.text = p ? String(p.longitude) : ""
        description.text = p ? p.description : ""; type.currentIndex = p && p.kind === "rest" ? 1 : 0
        editPlace = true
    }
    onVisibleChanged: if (!visible) { refreshTimer.stop(); calls = ({}); epoch++ }
    Timer { id: refreshTimer; interval: 450; onTriggered: planner.calculate() }
    Connections {
        target: controller
        ignoreUnknownSignals: true
        function onRouteResponse(callId, action, result, error) {
            if (!planner.visible || planner.calls[callId] === undefined) return
            const current = planner.calls[callId] === planner.epoch
            const copy = Object.assign({}, planner.calls); delete copy[callId]; planner.calls = copy
            if (!current && action !== "places" && action !== "place") return
            if (action === "places") {
                planner.placesError = error || ""
                if (!error) planner.places = result
                return
            }
            if (action === "view") planner.loading = false
            if (action === "correction") {
                corrections.finished(error)
                if (!error) planner.refreshView()
                return
            }
            if (error) { planner.errorText = error; return }
            if (action === "place") {
                planner.places = planner.places.filter(p => p.id !== result.id).concat([result])
                stepForm.currentPlace = result.id; planner.editPlace = false
                if (planner.editing) planner.changed(planner.steps, planner.draft.departure)
                else if (planner.existing) planner.refreshView()
            } else if (action === "view") {
                planner.view = result; planner.draft = result.plan; planner.forecast = result; planner.errorText = result.error || ""
                planner.order = result.order
                // The route view contains the current sequence. The order catalogue
                // also identifies the visit kind, reference and preventive contract.
                const listed = (controller.workOrders || []).find(o => o.id === result.order.id)
                const details = listed ? listed.items : planner.items
                planner.items = result.items.map(row => Object.assign({},
                    details.find(item => item.target === row.target), row))
                planner.readOnly = !result.allow_edit
                if (planner.administrator && result.receipt)
                    Qt.callLater(function() {
                        if (planner.visible && planner.view.signature === result.signature && planner.view.revision === result.revision)
                            planner.call("review", {revision:result.revision, signature:result.signature, receipt:result.receipt})
                    })
            } else if (action === "preview") {
                planner.forecast = result; planner.errorText = ""
            } else if (action === "event") {
                planner.refreshView()
            } else if (action === "remove") {
                planner.removed()
            }
        }
    }

    Caption { text: "Rota de trabalho"; font.bold: true; font.pixelSize: 22 }
    ColumnLayout {
        visible: planner.confirmLeave
        Layout.fillWidth: true
        Caption { text: "Sair e perder as alterações por guardar nesta rota?" }
        Action { text: "Continuar a editar"; onClicked: planner.confirmLeave = false }
        Action { text: "Sair sem guardar"; onClicked: planner.discardAndExit() }
    }
    Caption {
        text: planner.order.start ? "Ordem de " + planner.wall(planner.order.start + "T" + planner.order.start_time)
                + " a " + planner.wall(planner.order.due + "T" + planner.order.due_time) : ""
    }
    BusyIndicator { running: planner.loading || !!Object.keys(planner.calls).length; visible: running; Layout.alignment: Qt.AlignHCenter }
    Caption { visible: !!text; text: planner.errorText; color: "#9b3431" }
    Caption { visible: !!text; text: planner.placesError; color: "#9b3431" }
    Caption { visible: !!text; text: (planner.view.changes || []).join("\n"); color: "#77531b" }
    Caption { visible: !!planner.view.closed; text: "Histórico da rota · horas de Portugal continental"; font.bold: true }
    RouteCorrections {
        id: corrections
        Layout.fillWidth: true
        routePlanner: planner
    }
    Caption {
        visible: planner.forecast.crosses_midnight === true
        text: "Há trabalho ou viagem a atravessar a meia-noite. Se estiver prevista uma pausa, insira uma passagem de dia."
        color: "#77531b"
    }
    Action {
        visible: (!!planner.placesError || !!planner.errorText) && !planner.editPlace
        text: "Tentar novamente"
        enabled: !Object.keys(planner.calls).length
        onClicked: {
            if (planner.placesError) planner.call("places")
            if (planner.errorText) {
                if (planner.existing && !planner.editing) planner.refreshView()
                else planner.calculate()
            }
        }
    }
    ColumnLayout {
        Layout.fillWidth: true
        visible: planner.forecast.conflict || (planner.canEdit && planner.editing)
        Caption { visible: planner.forecast.conflict === true; text: "A chegada atinge ou ultrapassa o fim da ordem."; color: "#9b3431" }
        Caption { text: "Fim da ordem · data e hora" }
        Field { id: newDue; text: (planner.order.due || "") + "T" + (planner.order.due_time || "23:59"); placeholderText: "AAAA-MM-DDTHH:MM" }
        Action {
            text: "Aplicar prazo"; enabled: /^\d{4}-\d{2}-\d{2}T([01]\d|2[0-3]):[0-5]\d$/.test(newDue.text) && planner.canEdit
            onClicked: {
                planner.order = Object.assign({}, planner.order, {due:newDue.text.slice(0,10),due_time:newDue.text.slice(11)})
                planner.changed(planner.steps, planner.draft.departure)
            }
        }
    }
    Caption {
        readonly property var last: (planner.forecast.rows || []).slice(-1)[0]
        visible: !!last && !!last.arrived
        text: last ? (planner.view.closed ? "Chegada registada · " : "Chegada prevista · ") + planner.wall(last.arrived) : ""
        font.bold: true
    }
    Action {
        visible: planner.canEdit && !planner.edited && !planner.moving
        text: planner.arranging ? "Ver agenda" : "Organizar etapas"
        onClicked: planner.arranging = !planner.arranging
    }
    Caption { visible: !!planner.moving; text: "Escolha onde inserir a etapa." }
    Action { visible: !!planner.moving; text: "Cancelar movimento"; onClicked: planner.moving = "" }
    Repeater {
        model: planner.loading || !!planner.edited ? [] : planner.steps
        delegate: ColumnLayout {
            id: row
            required property var modelData
            required property int index
            Layout.fillWidth: true
            readonly property var leg: (planner.forecast.rows || [])[index] || ({})
            readonly property var actual: (planner.view.history || {})[modelData.id] || ({})
            readonly property bool performed: !!actual.point
            readonly property bool movable: modelData.kind === "visit" || modelData.kind === "night"
            readonly property string day: leg.arrived ? leg.arrived.slice(0,10) : ""
            Caption {
                visible: !!row.day && (row.index === 0 || (planner.forecast.rows[row.index - 1].arrived || "").slice(0,10) !== row.day)
                text: planner.dayLabel(row.day); font.bold: true; font.pixelSize: 18
            }
            Caption {
                readonly property var total: planner.totals[row.day]
                visible: !!total && (row.index === 0 || (planner.forecast.rows[row.index - 1].arrived || "").slice(0,10) !== row.day)
                text: total ? "Intervenções " + planner.duration(total.work) + " · Viagens " + planner.duration(total.travel)
                              + (total.visit ? " · Visitas " + planner.duration(total.visit) : "") : ""
            }
            Caption {
                readonly property var previous: row.index ? (planner.forecast.rows || [])[row.index-1] : null
                visible: !!previous && previous.kind === "night" && !!previous.departed
                text: visible ? "Partida · " + previous.point.name + " · " + previous.departed.slice(11,16) : ""
            }
            Action {
                visible: !!planner.moving && row.index > 0 && planner.moving !== row.modelData.id && !row.performed
                text: "Inserir antes de " + planner.placeName(row.modelData)
                onClicked: planner.moveBefore(row.modelData.id)
            }
            Frame {
                Layout.fillWidth: true
                background: Rectangle { radius: 8; color: row.performed ? "#f2f4f4" : "white"; border.color: "#b9cccd" }
                contentItem: ColumnLayout {
                    Caption { text: planner.title(row.modelData); font.bold: true; font.pixelSize: 16 }
                    Caption {
                        visible: !row.performed && !!text
                        text: (row.leg.point || (planner.view.points || {})[row.modelData.id] || {}).address || ""
                    }
                    Caption {
                        visible: row.performed && !!row.actual.point.address
                        text: visible ? row.actual.point.address : ""
                    }
                    Caption {
                        visible: row.leg.seconds !== undefined && row.index > 0 && !row.performed
                        text: (row.leg.seconds ? "Viagem · " + planner.duration(row.leg.seconds) : "Mesmo local")
                            + (row.leg.traffic_delay_seconds === undefined ? ""
                               : row.leg.traffic_delay_seconds > 0
                                 ? " · atraso por trânsito: " + planner.duration(row.leg.traffic_delay_seconds)
                                 : " · sem atraso de trânsito previsto")
                            + (row.leg.delayed ? " · previsão a partir de agora" : "")
                    }
                    Caption {
                        visible: !!row.leg.arrived && !row.performed
                        text: !row.leg.arrived ? "" : row.modelData.kind === "start" ? "Saída " + row.leg.departed.slice(11,16)
                            : "Chegada " + row.leg.arrived.slice(11,16) + (row.modelData.kind === "end" ? "" :
                               row.modelData.kind === "night" ? " · Saída no dia seguinte às " + row.leg.departed.slice(11,16)
                               : " · Saída " + row.leg.departed.slice(11,16))
                    }
                    Caption {
                        visible: row.performed
                        text: [row.actual.arrived ? (row.actual.arrived_original ? "Chegada corrigida " : "Chegada registada ")
                                   + planner.wall(row.actual.arrived_local) : "",
                               row.actual.departed ? (row.modelData.kind === "item" ? "Intervenção terminada " :
                                   row.actual.departed_original ? "Saída corrigida " : "Saída registada ")
                                   + planner.wall(row.actual.departed_local) : ""].filter(Boolean).join("   ·   ")
                    }
                    Caption { visible: !!planner.view.closed && row.modelData.kind === "night"; text: "Saída planeada para o dia seguinte · " + row.modelData.leave }
                    Caption { visible: !!planner.view.closed && !row.performed; text: "Sem passagem registada" }
                    Repeater {
                        model: planner.view.allow_correction && !planner.editing && row.modelData.kind !== "item"
                               ? ["arrived", "departed"].filter(key => row.actual[key] || corrections.canRestore(row.modelData, key)) : []
                        delegate: Action {
                            required property string modelData
                            text: (row.actual[modelData] ? "Corrigir " : "Repor ") + (modelData === "arrived" ? "chegada" : "saída")
                            enabled: !planner.loading && !Object.keys(planner.calls).length
                            onClicked: corrections.begin(row.modelData, modelData, row.actual)
                        }
                    }
                    Caption { visible: row.modelData.kind === "visit" || row.modelData.kind === "item"; text: "Duração · " + planner.duration(row.modelData.minutes * 60) }
                    Action {
                        visible: planner.arranging && planner.canEdit && !row.performed && !planner.moving
                        text: ({start:"Editar partida",end:"Editar chegada",night:"Editar passagem de dia",visit:"Editar paragem",item:"Editar duração"})[row.modelData.kind]
                        onClicked: planner.openStep(row.modelData)
                    }
                    Action {
                        visible: !planner.administrator && !planner.view.closed && row.modelData.kind !== "item" && !row.actual.departed
                                 && !(row.modelData.kind === "end" && row.actual.arrived) && !!planner.view.signature
                        readonly property string event: row.modelData.kind === "start" || row.actual.arrived ? "departed" : "arrived"
                        text: event === "arrived" ? "Registar chegada" : "Registar saída"
                        enabled: !Object.keys(planner.calls).length && (row.modelData.kind !== "end" || planner.view.completed)
                        onClicked: planner.call("event", {step:row.modelData.id, event:event, revision:planner.view.revision, signature:planner.view.signature})
                    }
                }
            }
            RowLayout {
                Layout.fillWidth: true
                visible: planner.arranging && planner.canEdit && !planner.moving && row.index < planner.steps.length - 1 && !planner.edited
                Button { Layout.fillWidth: true; text: "+ Paragem"; onClicked: planner.openStep({id:controller.newOrderId(),kind:"visit",minutes:0}, planner.steps[row.index+1].id) }
                Button { Layout.fillWidth: true; text: "Dia seguinte"; onClicked: planner.openStep({id:controller.newOrderId(),kind:"night"}, planner.steps[row.index+1].id) }
            }
        }
    }
    Frame {
        id: stepForm
        visible: !!planner.edited && !planner.editPlace
        Layout.fillWidth: true
        property string kind: ""
        property string currentPlace: ""
        contentItem: ColumnLayout {
            Caption { text: ({start:"Partida",end:"Chegada",item:"Duração da intervenção",visit:"Visita intermédia",night:"Passagem de dia"})[stepForm.kind] || ""; font.bold: true }
            ComboBox {
                Layout.fillWidth: true; visible: stepForm.kind !== "item"
                model: planner.places; textRole: "name"; valueRole: "id"
                delegate: ItemDelegate {
                    required property var modelData
                    width: parent ? parent.width : implicitWidth
                    text: (modelData.kind === "office" ? "Sede · " : "Repouso · ") + modelData.name + "\n" + modelData.address
                }
                currentIndex: planner.places.findIndex(p => p.id === stepForm.currentPlace)
                displayText: currentIndex < 0 ? "Escolher Sede ou local de repouso" : currentText
                onActivated: stepForm.currentPlace = currentValue
            }
            Caption { visible: stepForm.kind !== "item" && !!text; text: (planner.places.find(p => p.id === stepForm.currentPlace) || {}).address || "" }
            Action { visible: stepForm.kind !== "item"; text:"Criar local"; onClicked: planner.openPlace(null) }
            Action { visible: stepForm.kind !== "item" && !!stepForm.currentPlace; text:"Editar local do catálogo"; onClicked: planner.openPlace(planner.places.find(p => p.id === stepForm.currentPlace)) }
            Caption { visible: minutes.visible; text: "Duração prevista (minutos)" }
            Field { id: minutes; visible: stepForm.kind === "item" || stepForm.kind === "visit"; inputMethodHints: Qt.ImhDigitsOnly; validator: IntValidator { bottom:0; top:1440 } }
            Caption { visible: leave.visible; text: "Saída no dia seguinte (HH:MM)" }
            Field { id: leave; visible: stepForm.kind === "night"; maximumLength:5 }
            Caption { visible: departure.visible; text: "Início da rota (AAAA-MM-DDTHH:MM)" }
            Field { id: departure; visible: stepForm.kind === "start"; maximumLength:16 }
            Action {
                text:"Aplicar"; enabled: !planner.editPlace && (stepForm.kind === "item" || !!stepForm.currentPlace)
                    && (!minutes.visible || minutes.acceptableInput) && (!leave.visible || /^([01]\d|2[0-3]):[0-5]\d$/.test(leave.text))
                    && (!departure.visible || /^\d{4}-\d\d-\d\dT([01]\d|2[0-3]):[0-5]\d$/.test(departure.text))
                onClicked: planner.saveStep()
            }
            Action {
                visible: !planner.insertBefore && (stepForm.kind === "night" || stepForm.kind === "visit")
                text: stepForm.kind === "night" ? "Mover passagem de dia" : "Mover paragem"
                onClicked: { planner.moving = planner.edited; planner.edited = "" }
            }
            Action {
                visible: !planner.insertBefore && (stepForm.kind === "night" || stepForm.kind === "visit")
                text: stepForm.kind === "night" ? "Remover passagem de dia" : "Remover paragem"
                onClicked: { const next = planner.steps.filter(s => s.id !== planner.edited); planner.edited = ""; planner.changed(next,planner.draft.departure) }
            }
            Action { text:"Cancelar edição"; onClicked: { planner.edited = ""; planner.insertBefore = ""; planner.editPlace = false } }
        }
    }
    Frame {
        Layout.fillWidth: true; visible: planner.editPlace
        contentItem: ColumnLayout {
            Caption { text: planner.placeId ? "Editar local" : "Novo local"; font.bold: true }
            ComboBox { id:type; Layout.fillWidth:true; model:["Sede","Local de repouso"] }
            Field { id:nameInput; placeholderText:"Nome"; maximumLength:160 }
            Field { id:address; placeholderText:"Morada"; maximumLength:400 }
            Field { id:lat; placeholderText:"Latitude" }
            Field { id:lng; placeholderText:"Longitude" }
            Field { id:description; placeholderText:"Descrição"; maximumLength:2000 }
            Action {
                text:"Guardar local"; enabled: nameInput.text.trim() && address.text.trim() && lat.text.trim() && lng.text.trim() && !Object.keys(planner.calls).length
                onClicked: planner.call("place", {revision:planner.place.revision || 0, kind:type.currentIndex ? "rest" : "office",name:nameInput.text,
                    address:address.text,description:description.text,latitude:lat.text.replace(",","."),longitude:lng.text.replace(",",".")}, planner.placeId || controller.newOrderId())
            }
            Action { text:"Fechar ficha"; onClicked: planner.editPlace = false }
        }
    }
    Caption {
        visible: !!planner.forecast.rows && !planner.view.closed && !!text
        readonly property string provider: planner.forecastProvider()
        text: provider === "tomtom" ? "Previsão com trânsito · " + planner.forecast.attribution
              : provider === "google" ? "Google Maps" : ""
        font.bold: true
    }
    Action {
        text:"Guardar ordem com rota"; visible: planner.canEdit && planner.editing
        enabled: !!planner.forecast.preview && !planner.edited && !planner.moving && planner.writable
        onClicked: controller.saveOrder(Object.assign({}, planner.order,{route:planner.draft,preview:planner.forecast.preview}))
    }
    Action {
        text: "Recalcular horários"
        visible: planner.canEdit && planner.editing && !!planner.forecast.preview && !planner.edited && !planner.moving
        enabled: !Object.keys(planner.calls).length
        onClicked: planner.calculate()
    }
    Action {
        text: planner.confirmRemove ? "Confirmar remoção da rota" : "Remover rota"
        visible: planner.canEdit && planner.existing && !planner.edited && !planner.moving
        onClicked: { if (planner.confirmRemove) planner.call("remove",{revision:planner.order.revision}); else planner.confirmRemove = true }
    }
    Action { visible: planner.confirmRemove; text:"Manter rota"; onClicked: planner.confirmRemove = false }
}
