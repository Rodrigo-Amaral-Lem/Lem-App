// SPDX-License-Identifier: GPL-3.0-only
// Exercise both asynchronous deliveries and both traffic delay labels with synthetic data.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "../qml" as Pages

ApplicationWindow {
    id: screen
    width: 390
    height: 800
    visible: true
    property bool displayJobs: false
    property alias interventionMode: jobs.mode
    property alias selectedJob: jobs.selectedId
    property alias presentation: planner.forecast
    property alias localDrafts: source.localOrderDrafts
    property alias orders: source.workOrders
    function exerciseSave(kind, catalogueFirst) {
        displayJobs = true
        source.interventions = []
        jobs.list(kind)
        jobs.begin({id: "station", external_id: "QA-01"})
        jobs.submit()
        const record = [{id: jobs.requestId, reference: "QA-001", kind: kind, external_id: "QA-01"}]
        if (catalogueFirst) source.interventions = record
        source.interventionSaved(jobs.requestId, true, "Intervenção guardada.")
        const intermediate = jobs.mode
        if (!catalogueFirst) source.interventions = record
        return intermediate
    }
    QtObject {
        id: source
        property var user: ({id: "qa", role: "admin"})
        property bool authenticated: true
        property bool busy: false
        property bool refreshing: false
        property bool savingOrder: false
        property var interventions: []
        property var users: []
        property var workOrders: []
        property var localOrderDrafts: ({})
        property var stations: []
        signal interventionSaved(string id, bool ok, string text)
        function newOrderId() { return "qa-job" }
        function loadUsers() {}
        function refresh() {}
        function createIntervention(id, body) {}
        function loadCorrectiveContracts(id) {}
    }
    header: Button {
        implicitHeight: 88
        topPadding: 28
        text: screen.displayJobs ? "Ver rota de ensaio" : "Ensaiar criação"
        onClicked: {
            if (screen.displayJobs) screen.displayJobs = false
            else screen.exerciseSave("commissioning", false)
        }
    }
    Pages.Interventions {
        id: jobs
        anchors.fill: parent
        controller: source
        visible: screen.displayJobs
    }
    ScrollView {
        anchors.fill: parent
        visible: !screen.displayJobs
        contentWidth: availableWidth
        Pages.RoutePlanner {
            id: planner
            width: parent.width
            controller: source
            existing: true
            readOnly: true
            order: ({start: "2026-12-04", due: "2026-12-04", start_time: "08:00", due_time: "18:00"})
            draft: ({steps: [{id:"start",kind:"start"}, {id:"one",kind:"item",minutes:10}, {id:"end",kind:"end"}]})
            items: [{target:"one",external_id:"QA-01"}]
            view: ({completed:false, closed:false, points:{start:{name:"Escritório de ensaio"}, one:{name:"QA-01"}, end:{name:"Fim"}}})
            forecast: ({traffic_provider:"tomtom", attribution:"atribuição de ensaio", rows:[
                {id:"start", seconds:0},
                {id:"one", seconds:600, traffic_delay_seconds:120},
                {id:"end", seconds:420, traffic_delay_seconds:0}
            ]})
        }
    }
}
