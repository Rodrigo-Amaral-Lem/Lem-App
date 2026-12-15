# SPDX-License-Identifier: GPL-3.0-only
"""Exercise the actual menu, role gates, offline lists and task chooser with synthetic records."""
from pathlib import Path
from shiboken6 import delete

source = Path(__file__).with_name("test_report_tabs.py")
prefix = source.read_text(encoding="utf-8").partition("def run_tests():")[0]
prefix = prefix.replace('values["photosByCheckpoint"] = {}', """
values.update(workOrders=[], interventions=[], workCandidates=[], savingOrder=False,
              planningDay="2026-12-15", photosByCheckpoint={})
""")
prefix = prefix.replace('Lem = type("Lem", (QObject,), attrs)', """
attrs["refreshStations"] = Slot(name="refreshStations")(lambda self: None)
attrs["refresh"] = Slot(name="refresh")(lambda self: None)
attrs["loadUsers"] = Slot(name="loadUsers")(lambda self: None)
attrs["loadCorrectiveContracts"] = Slot(str, name="loadCorrectiveContracts")(lambda self, sid: None)
attrs["newOrderId"] = Slot(result=str, name="newOrderId")(lambda self: "request")
attrs["refreshOrders"] = Slot(name="refreshOrders")(Slot(bool, name="refreshOrders")(lambda self, planner=False: None))
attrs["interventionSaved"] = Signal(str, bool, str)
created = []
def create(self, key, body):
    created.append((key, body))
attrs["createIntervention"] = Slot(str, "QVariantMap", name="createIntervention")(create)
shared = []
def share(self, key, body):
    shared.append((key, body))
attrs["shareIntervention"] = Slot(str, "QVariantMap", name="shareIntervention")(share)
Lem = type("Lem", (QObject,), attrs)
""")
exec(compile(prefix, str(source), "exec"), globals())


def control(name):
    item = find_visual(w.contentItem(), name)
    assert item is not None, name
    return item


def navigate(name):
    pointer_click("navigationButton")
    assert js("navMenu.opened")
    trigger(name)
    assert not js("navMenu.visible")


def check_assignment(person):
    # On a fresh sign-in the request can arrive before the list of technicians.
    values["interventions"][1].update(technician=person["id"], report_id="draft", handoff="revision")
    values["users"] = []
    lem.changed.emit()
    navigate("commissioningDestination")
    trigger("job_service")
    combo = control("assignedTechnician")
    save = control("saveAssignment")
    assert not save.isEnabled()
    assert combo.property("displayText") == "Técnico indisponível na lista"
    other = dict(id="second", name="Outra equipa", role="tech")
    values["users"] = [other, person]
    lem.changed.emit()
    QTest.qWait(100)
    assert combo.property("currentText") == person["name"], combo.property("currentText")
    assert not save.isEnabled()
    combo.forceActiveFocus()
    QTest.keyClick(w, Qt.Key.Key_Up)
    QTest.qWait(80)
    assert combo.property("currentText") == other["name"]
    assert save.isEnabled() and save.property("movesDraft")
    values["users"] = [person, other]
    lem.changed.emit()
    QTest.qWait(80)
    assert combo.property("currentText") == other["name"]
    trigger("saveAssignment")
    assert shared[-1] == ("service", dict(technician="second", previous="tech", handoff="revision"))
    lem.interventionSaved.emit("service", False, "Falha de teste")
    values["users"] = [person]
    lem.changed.emit()
    QTest.qWait(80)
    assert not save.isEnabled()
    trigger("jobsBack")
    trigger("job_service")
    assert combo.property("currentText") == person["name"]
    combo.forceActiveFocus()
    QTest.keyClick(w, Qt.Key.Key_Up)
    QTest.qWait(80)
    assert combo.property("currentText") == "Sem atribuição individual"
    trigger("saveAssignment")
    assert shared[-1] == ("service", dict(technician=None, previous="tech"))
    lem.interventionSaved.emit("service", False, "Falha de teste")
    trigger("jobsBack")
    trigger("newIntervention")
    trigger("chooseStation_pcve")
    new_technician = control("newTechnician")
    new_technician.forceActiveFocus()
    QTest.keyClick(w, Qt.Key.Key_Down)
    values["users"] = [other, person]
    lem.changed.emit()
    QTest.qWait(80)
    assert new_technician.property("currentText") == person["name"]
    trigger("createIntervention")
    assert created[-1] == ("request", dict(kind="commissioning", station_id="pcve", technician="tech"))
    lem.interventionSaved.emit("request", False, "Falha de teste")
    trigger("jobsBack")
    trigger("jobsBack")
    print("PASS: delayed and reordered users, unavailable assignment, explicit handoff and removal")


def check():
    w.resize(390, 844)
    w.setProperty("androidCamera", True)
    js('splashActive=false; page="contracts"')
    values["stations"] = [dict(id="pcve", external_id="P-122",
                               details=dict(address="Praça da Sé · North gate", serial="123"))]
    values["interventions"] = [
        dict(id="repair", kind="corrective", reference="COR-12", external_id="P-122"),
        dict(id="service", kind="commissioning", reference="COM-17", external_id="P-122")]
    person = dict(id="tech", name="Ângela França · Field team", role="tech")
    visit = dict(id="item", kind="corrective", reference="COR-12", external_id="P-122",
                 target="repair", state="pending", available=True, drafts=[])
    values["users"] = [person]
    values["workCandidates"] = [visit]
    values["workOrders"] = [dict(id="one", code="OT-01", technicians=[person], items=[visit],
                                 started=True, start="2026-12-14", due="2026-12-16", following=True)]
    lem.changed.emit()
    QTest.qWait(120)
    navigate("managementDestination")
    assert js('page === "admin" && adminArea.visible && !contractChrome.visible')
    for name, index in [("managePreventive", 0), ("managePresentation", 1), ("manageAccounts", 2)]:
        trigger(name)
        assert js(f'contractChrome.visible && adminArea.currentIndex === {index}')
        trigger("managementBack")
        assert js("adminArea.visible")
    trigger("manageCorrective")
    assert js('jobsPage.mode === "contracts"')
    trigger("jobsBack")
    assert js("adminArea.visible")
    navigate("ordersDestination")
    assert control("order_one").property("status") == "Em curso · 0 de 1 intervenção"
    for query in ["p-122", "FRANÇA", "Field", "OT-01", "cor-12"]:
        control("orderSearch").setProperty("text", query)
        assert js("orderPage.matches.length") == 1
    control("orderSearch").setProperty("text", "absent")
    assert js("orderPage.matches.length") == 0
    control("orderSearch").setProperty("text", "")
    trigger("order_one")
    assert js('orderPage.mode === "detail"')
    trigger("orderBack")
    trigger("toggleUnfollowedOrders")
    assert js("!orderPage.matches.length")
    trigger("toggleUnfollowedOrders")
    values["authenticated"] = True
    lem.changed.emit()
    trigger("newOrder")
    assert js('orderPage.mode === "edit"'), (js("orderPage.mode"), errors)
    trigger("toggleCandidates")
    assert js("orderPage.choosingTasks")
    trigger("candidate_repair")
    assert js('!orderPage.choosingTasks && orderPage.targets[0].target === "repair"')
    trigger("orderBack")
    check_assignment(person)
    values["user"] = person
    values["authenticated"] = False
    lem.changed.emit()
    QTest.qWait(100)
    pointer_click("navigationButton")
    assert not control("managementDestination").isVisible()
    trigger("correctiveDestination")
    assert js('jobsPage.jobs.length === 1 && jobsPage.jobs[0].id === "repair"')
    assert not control("newIntervention").isEnabled()
    trigger("job_repair")
    assert control("openJob").property("text") == "Abrir ordem OT-01"
    trigger("openJob")
    assert js('page === "orders" && orderPage.mode === "detail"')
    trigger("orderBack")
    assert js('page === "interventions" && jobsPage.selectedId === "repair"')
    trigger("jobsBack")
    values["authenticated"] = True
    lem.changed.emit()
    for destination, kind in [("correctiveDestination", "corrective"),
                              ("commissioningDestination", "commissioning")]:
        navigate(destination)
        assert js("jobsPage.kind") == kind
        trigger("newIntervention")
        assert js('jobsPage.mode === "pick"')
        control("jobStationSearch").setProperty("text", "PRAÇA")
        trigger("chooseStation_pcve")
        assert js('jobsPage.mode === "create" && jobsPage.station.id === "pcve"')
        trigger("jobsBack")
        assert js('jobsPage.mode === "pick"')
        trigger("chooseStation_pcve")
        trigger("createIntervention")
        expected = dict(kind=kind, station_id="pcve")
        if kind == "corrective":
            expected["contract_id"] = None
        assert created[-1] == ("request", expected), created
        lem.interventionSaved.emit("request", False, "Falha de teste")
        assert js('jobsPage.mode === "create" && !jobsPage.saving')
        trigger("jobsBack")
        trigger("jobsBack")
    trigger("accountButton")
    trigger("updatesSection")
    assert control("checkForUpdatesButton").isVisible()
    trigger("serverSection")
    assert control("serverField").isVisible() and not control("checkForUpdatesButton").isVisible()
    trigger("accountClose")
    js("openLegalNotice()")
    QTest.qWait(150)
    assert js("legalSection.expanded && !serverSection.expanded")
    trigger("accountClose")
    assert not errors, errors
    print("PASS: role-aware menus, order search, linked OT, both request types, retry, Back and account sections")


try:
    check()
finally:
    delete(engine)
