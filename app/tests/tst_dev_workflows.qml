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

    function test_googleAttribution_data() {
        return [
            {tag: "no-lookup", provider: "", finalLatitude: 41, expected: false},
            {tag: "short-google-trip", provider: "google", finalLatitude: 42, expected: true},
            {tag: "legacy-same-site", finalLatitude: 41, expected: false},
            {tag: "legacy-short-trip", finalLatitude: 42, expected: true},
            {tag: "legacy-recorded-trip", finalLatitude: 42, recorded: true, expected: false}
        ]
    }

    function test_googleAttribution(row) {
        fixture.displayJobs = false
        const original = fixture.presentation
        const forecast = {rows: [
            {seconds: 0, point: {latitude: "41,0", longitude: "-8"}},
            {seconds: 0, point: {latitude: row.finalLatitude, longitude: -8},
             actual: row.recorded ? {arrived: "2026-12-04T08:30:00Z"} : {}}
        ]}
        if (row.provider !== undefined) forecast.traffic_provider = row.provider
        try {
            fixture.presentation = forecast
            tryVerify(() => textVisible(fixture.contentItem, "Google Maps") === row.expected)
        } finally {
            fixture.presentation = original
        }
    }
}
