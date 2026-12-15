// SPDX-License-Identifier: GPL-3.0-only
import QtQuick
import QtTest
import "../qml" as Pages

TestCase {
    name: "DevWorkflows"
    when: windowShown

    DevTrafficInterventionFixture { id: fixture }

    function test_intervention_data() {
        return [
            {tag: "commissioning-ack-first", kind: "commissioning", catalogueFirst: false},
            {tag: "commissioning-catalogue-first", kind: "commissioning", catalogueFirst: true},
            {tag: "corrective-ack-first", kind: "corrective", catalogueFirst: false},
            {tag: "corrective-catalogue-first", kind: "corrective", catalogueFirst: true}
        ]
    }

    function test_intervention(row) {
        const intermediate = fixture.exerciseSave(row.kind, row.catalogueFirst)
        compare(intermediate, row.catalogueFirst ? "detail" : "saved")
        tryCompare(fixture, "interventionMode", "detail")
        compare(fixture.selectedJob, "qa-job")
    }

    function textVisible(item, expected) {
        if (!item || !item.visible) return false
        if (typeof item.text === "string" && item.text.indexOf(expected) >= 0) return true
        for (const child of item.children || [])
            if (textVisible(child, expected)) return true
        return false
    }

    function test_localIntervention() {
        fixture.exerciseSave("corrective", true)
        const open = findChild(fixture.contentItem, "openJob")
        try {
            fixture.localDrafts = {"qa-job": {id: "local", item: "", closed: false}}
            fixture.interventionMode = "list"
            const row = findChild(fixture.contentItem, "job_qa-job")
            compare(row.status, "Rascunho · por sincronizar")
            fixture.interventionMode = "detail"
            tryCompare(open, "text", "Abrir rascunho")
            tryVerify(() => textVisible(fixture.contentItem, "Corretiva · Rascunho · por sincronizar"))
            fixture.localDrafts = {"qa-job": {id: "local", item: "", synced: true}}
            tryVerify(() => textVisible(fixture.contentItem, "Corretiva · Rascunho"))
            verify(!textVisible(fixture.contentItem, "por sincronizar"))
            fixture.orders = [{id: "order", code: "OT-01", items: [{id: "visit", target: "qa-job", state: "pending"}]}]
            fixture.localDrafts = {visit: {id: "local", item: "visit", closed: true}}
            tryVerify(() => textVisible(fixture.contentItem, "Corretiva · Fechado · por sincronizar"))
            tryCompare(open, "text", "Abrir ordem OT-01")
            fixture.localDrafts = {visit: {id: "local", item: "visit", closed: true, synced: true}}
            tryVerify(() => textVisible(fixture.contentItem, "Corretiva · Relatório fechado"))
            fixture.localDrafts = {}
            tryVerify(() => textVisible(fixture.contentItem, "Corretiva · Por fazer"))
        } finally {
            fixture.localDrafts = {}
            fixture.orders = []
        }
    }

    Component {
        id: orderFixture
        Pages.WorkOrders {
            width: 390
            height: 640
            controller: QtObject {
                property var user: ({id: "field", role: "tech"})
                property bool authenticated: false
                property bool busy: false
                property bool savingOrder: false
                property bool supportsWorkRoutes: false
                property string planningDay: "2026-12-15"
                property var localOrderDrafts: ({})
                property var workOrders: [{id: "order", code: "OT-01", technicians: [], started: true,
                    start: "2026-12-15", due: "2026-12-16", items: [{id: "visit", target: "qa-job",
                    kind: "corrective", external_id: "QA-01", state: "pending", drafts: [], available: true}]}]
            }
        }
    }

    function test_localVisit() {
        const page = createTemporaryObject(orderFixture, fixture.contentItem)
        verify(page)
        page.choose("order")
        tryVerify(() => textVisible(page, "Por fazer"))
        page.controller.localOrderDrafts = {"qa-job": {id: "local", item: "", synced: true}}
        tryVerify(() => textVisible(page, "Em preenchimento"))
        verify(!textVisible(page, "por sincronizar"))
        page.controller.localOrderDrafts = {visit: {id: "local", item: "visit", closed: true, synced: false}}
        tryVerify(() => textVisible(page, "Fechado · por sincronizar"))
        compare(page.result(page.controller.workOrders[0]), "Em curso · 0 de 1 intervenção")
        page.controller.localOrderDrafts = {visit: {id: "local", item: "visit", closed: true, synced: true}}
        tryVerify(() => textVisible(page, "Relatório fechado"))
        compare(page.result(page.controller.workOrders[0]), "A aguardar atualização · 1 de 1 intervenção")
        verify(!textVisible(page, "Assinalar impedimento"))
        verify(textVisible(page, "Consultar relatório"))
        verify(!textVisible(page, "Recuperar rascunho local"))
        const order = page.controller.workOrders[0]
        const next = {id: "next", state: "pending"}
        compare(page.result({started: true, due: order.due, items: order.items.concat(next)}),
                "Em curso · 1 de 2 intervenções")
        compare(page.result({started: true, due: order.due, items: [next]}),
                "Em curso · 0 de 1 intervenção")
    }

    function test_trafficLabels() {
        fixture.displayJobs = false
        for (const label of ["atraso por trânsito: 2 min", "sem atraso de trânsito previsto",
                             "Previsão com trânsito · atribuição de ensaio"])
            tryVerify(() => textVisible(fixture.contentItem, label), 3000, label)
    }

    function test_forecastWithoutProvider() {
        fixture.displayJobs = false
        const original = fixture.presentation
        try {
            fixture.presentation = {traffic_provider: "", rows: [{seconds: 0}]}
            tryVerify(() => !textVisible(fixture.contentItem, "Previsão com trânsito"))
        } finally {
            fixture.presentation = original
        }
    }
}
