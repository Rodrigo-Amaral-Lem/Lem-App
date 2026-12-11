// SPDX-License-Identifier: GPL-3.0-only
import QtQuick
import QtTest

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
