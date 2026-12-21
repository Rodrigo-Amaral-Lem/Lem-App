// SPDX-License-Identifier: GPL-3.0-only
// Part of LEM. See the accompanying LICENSE for license terms and warranty disclaimer.

#include "Lem.h"
#include <QGuiApplication>
#include <QTemporaryDir>
#include <QImage>
#include <QDir>
#include <QFile>
#include <QElapsedTimer>
#include <QDebug>
#define CHECK(x) do {if(!(x)){qCritical()<<"FAIL"<<__LINE__<<#x;return false;}} while(false)
struct LemReviewTest {
 static bool remoteSourceReload(const QString &root) {
  Lem client(root);
  client.demo();
  const auto targetId = client.m_current.value("id").toString();
  const QString sourceId = "remote-source";
  auto charger = client.m_chargers.first().toObject();
  charger["id"] = "remote-charger";
  charger["external_id"] = "PCVE-DEMO-002";
  charger["reports"] = QJsonArray{QJsonObject{{"id", sourceId}, {"status", "closed"}}};
  client.m_chargers.append(charger);
  client.m_catalogues[client.m_contract] = client.m_chargers;
  emit client.changed();

  // The catalogue offers a report that has never been opened on this device.
  const auto choices = client.measurementCopySources();
  CHECK(choices.size() == 1 && choices.first().toMap().value("id") == sourceId);
  client.copyMeasurementsFrom(sourceId);
  CHECK(client.m_copyScope.isEmpty());
  CHECK(!client.m_reports.contains(sourceId));

  // Supply the GET result at the same boundary as an online copy.
  auto source = client.m_current;
  source["id"] = sourceId;
  source["charger_id"] = charger.value("id");
  source["status"] = "closed";
  const QJsonObject reading{{"value", "400 V"}, {"notes", "Ângela · medição / reading"}};
  source["payload"] = QJsonObject{{"answers", QJsonObject{{"MAN.04", reading}}}};
  client.m_copyScope = "MAN";
  client.m_qveCopyTarget = targetId;
  client.beginQveCopy(source);
  CHECK(client.m_copyScope.isEmpty());
  CHECK(!client.m_reports.contains(sourceId));
  client.answer("MAN.11", "30", "");
  client.answer("MAN.13", "23", "");
  client.applyContractPresentations();
  CHECK(client.persist());
  client.loadUser();
  CHECK(!client.localSaveError());
  CHECK(!client.m_reports.contains(sourceId));
  const auto target = client.m_reports.value(targetId).toObject();
  const auto answers = target.value("payload").toObject().value("answers").toObject();
  CHECK(answers.value("MAN.04").toObject().value("notes") == reading.value("notes"));
  CHECK(answers.value("MAN.11").toObject().value("value") == "30");
  CHECK(answers.value("MAN.13").toObject().value("value") == "23");
  CHECK(answers.value("MAN.13").toObject().value("assessment") == "OK");
  return true;
 }

 static bool wait(Lem &client) {
  QElapsedTimer timer;
  timer.start();
  const auto pending = [&] {
   return !client.copyingGroup().isEmpty() || !client.queuedCopyGroup().isEmpty() ||
          !client.m_qveCopyTarget.isEmpty() || client.attachingFiles();
  };
  while (pending() && timer.elapsed() < 3000) QCoreApplication::processEvents();
  return !pending();
 }

 static bool damagedSource(const QString &root) {
  Lem client(root);
  client.demo();
  QImage image(40, 30, QImage::Format_RGB32);
  image.fill(Qt::cyan);
  const auto input = root + "/reading.png";
  CHECK(image.save(input));
  const auto sourceId = client.m_current.value("id").toString();
  client.answer("MAN.04", "400 V", "Origem / source");
  client.attach("MAN.04", QUrl::fromLocalFile(input));
  client.attach("QVE.01", QUrl::fromLocalFile(input));
  const auto source = client.m_current;
  const auto sourcePhoto = source.value("photos").toArray().first().toObject();
  CHECK(sourcePhoto.value("checkpoint") == "MAN.04" && !sourcePhoto.contains("digest"));
  const auto sourceFile = QUrl(sourcePhoto.value("path").toString()).toLocalFile();
  QFile file(sourceFile);
  CHECK(file.open(QIODevice::ReadOnly));
  const auto bytes = file.readAll();
  file.close();
  CHECK(bytes.size() > 8 && sourcePhoto.value("size").toInteger() == bytes.size());

  auto charger = client.m_chargers.first().toObject();
  charger["id"] = "target";
  charger["external_id"] = "PCVE-DEMO-002";
  client.m_chargers.append(charger);
  CHECK(client.openReport("target"));
  const auto targetId = client.m_current.value("id").toString();
  client.answer("MAN.04", "398 V", "Medição válida / valid reading");
  client.attach("MAN.04", QUrl::fromLocalFile(input));
  CHECK(client.flushEdits());
  const auto target = client.m_current;
  const auto targetPhoto = target.value("photos").toArray().first().toObject();
  const auto targetFile = QUrl(targetPhoto.value("path").toString()).toLocalFile();
  CHECK(targetFile != sourceFile && !QImage(targetFile).isNull());
  const QDir folder(client.cacheDir() + "/photos");
  const auto originalFiles = folder.entryList(QDir::Files);

  // A short read, extra bytes and a damaged final PNG chunk all lack a digest.
  // None may replace an existing answer, its image or its removal queue.
  auto badChecksum = bytes;
  badChecksum[badChecksum.size() - 1] = 0;
  for (const auto &damaged : {bytes.left(8), bytes + "extra", badChecksum}) {
   CHECK(file.open(QIODevice::WriteOnly | QIODevice::Truncate));
   CHECK(file.write(damaged) == damaged.size());
   file.close();
   client.copyMeasurementsFrom(sourceId);
   CHECK(wait(client));
   CHECK(client.m_current == target);
   CHECK(folder.entryList(QDir::Files) == originalFiles);
   CHECK(!QImage(targetFile).isNull());
  }

  // Leaving before either copy completes must also work if the last one
  // fails. Only the successful QVE copy should be added to the journal.
  client.copyQveFrom(sourceId);
  client.copyMeasurementsFrom(sourceId);
  CHECK(client.queuedCopyGroup() == "MAN");
  client.reportSyncBoundary();
  CHECK(wait(client));
  CHECK(client.message().startsWith("MAN falhou. QVE copiado."));
  CHECK(!client.m_releaseCopyOnExit && !client.copyLocksCheckpoint(targetId, "MAN.04"));
  CHECK(client.flushEdits());
  client.loadUser();
  CHECK(!client.localSaveError());
  const auto restored = client.m_reports.value(targetId).toObject();
  const auto payload = restored.value("payload").toObject();
  CHECK(payload.contains("qve_copy") && !payload.contains("measurement_copy"));
  CHECK(payload.value("answers").toObject().value("MAN.04") ==
        target.value("payload").toObject().value("answers").toObject().value("MAN.04"));
  CHECK(restored.value("photos").toArray().contains(targetPhoto) && !QImage(targetFile).isNull());
  CHECK(restored.value("dirty").toBool() && !restored.value("_defer_photo_sync").toBool());
  return true;
 }

 static bool catalogueProtection(Lem &client, QJsonObject source, const QString &root) {
  const auto sourceId = source.value("id").toString();
  const auto targetId = client.m_current.value("id").toString();
  const auto owner = source.value("owner_id").toString();
  source["revision"] = 1;
  source.remove("_defer_photo_sync");
  client.m_reports[sourceId] = source;
  client.answer("MAN.04", "398 V", "Leitura real no destino");
  CHECK(client.flushEdits());
  const auto before = client.m_current;
  QJsonObject photo;
  for (const auto &entry : before.value("photos").toArray())
   if (entry.toObject().value("checkpoint") == "MAN.04") photo = entry.toObject();
  const auto destination = QUrl(photo.value("path").toString()).toLocalFile();
  CHECK(!photo.isEmpty() && QFile::exists(destination));
  const auto catalogue = [&](int revision, const QString &state, const QString &technician) {
   auto charger = client.m_chargers.first().toObject();
   charger["reports"] = QJsonArray{QJsonObject{
       {"id", sourceId}, {"revision", revision}, {"status", state}, {"owner_id", technician},
       {"started", source.value("started")}, {"finished", ""}, {"identifier", "QA"}}};
   client.m_chargers[0] = charger;
   client.m_catalogues[client.m_contract] = client.m_chargers;
   emit client.changed();
  };
  catalogue(2, "closed", owner);
  QString label;
  for (const auto &choice : client.measurementCopySources())
   if (choice.toMap().value("id").toString() == sourceId)
    label = choice.toMap().value("label").toString();
  CHECK(label.contains("Atualizar origem") && !label.contains("Concluído"));
  client.copyMeasurementsFrom(sourceId);
  CHECK(client.message().contains("Atualize o report de origem"));
  CHECK(client.m_current == before && QFile::exists(destination));
  CHECK(client.m_reports.value(sourceId).toObject() == source && client.m_transfers.isEmpty());

  // The catalogue display overlays dirty local edits. Check the original
  // summary too, without discarding either device's work.
  source["dirty"] = true;
  client.m_reports[sourceId] = source;
  catalogue(2, "draft", owner);
  client.copyMeasurementsFrom(sourceId);
  CHECK(client.message().contains("Sincronize o report de origem"));
  CHECK(client.m_current == before && client.m_reports.value(sourceId).toObject() == source);
  catalogue(1, "draft", "another-owner");
  client.copyQveFrom(sourceId);
  CHECK(client.copyingGroup().isEmpty() && client.m_current == before);

  // The pending group's source becomes obsolete before it starts. Only
  // QVE from the independent source should be saved and released for upload.
  catalogue(1, "draft", owner);
  client.copyQveFrom("measurement-source");
  client.copyMeasurementsFrom(sourceId);
  CHECK(client.queuedCopyGroup() == "MAN");
  catalogue(2, "closed", owner);
  client.reportSyncBoundary();
  CHECK(wait(client));
  CHECK(client.message().startsWith("MAN falhou. QVE copiado."));
  CHECK(client.message().contains("Sincronize o report de origem"));
  CHECK(!client.m_current.value("_defer_photo_sync").toBool());
  CHECK(client.m_autoSync.isActive() && client.needsTransferService());
  CHECK(client.m_current.value("payload").toObject().value("qve_copy").toObject()
            .value("source_report_id") == "measurement-source");
  CHECK(client.m_current.value("photos").toArray().contains(photo) && QFile::exists(destination));
  const auto reading = [](const QJsonObject &report) {
   return report.value("payload").toObject().value("answers").toObject().value("MAN.04");
  };
  CHECK(reading(client.m_current) == reading(before));
  client.m_token.clear();
  client.m_autoSync.stop();

  // A stale catalogue must not block a newer local source. The previous
  // queue's failure must not leak into a later successful offline copy.
  source["revision"] = 3;
  client.m_reports[sourceId] = source;
  catalogue(2, "draft", owner);
  client.copyMeasurementsFrom(sourceId);
  CHECK(wait(client));
  CHECK(client.message().startsWith("Cópia concluída"));
  CHECK(reading(client.m_current).toObject().value("value") == "400 V");

  // Fail the first copy after one staged file. The second group succeeds,
  // so its success must not erase the first failure in the two-line toast.
  const auto photos = source.value("photos").toArray();
  const auto earth = photos.last().toObject();
  CHECK(earth.value("checkpoint") == "MAN.20");
  const auto privateFile = QUrl(earth.value("path").toString()).toLocalFile();
  CHECK(privateFile.startsWith(root) && QFile::resize(privateFile, 8));
  client.answer("MAN.04", "398 V", "Manter / keep");
  client.copyMeasurementsFrom(sourceId);
  client.copyQveFrom(sourceId);
  CHECK(client.queuedCopyGroup() == "QVE");
  CHECK(wait(client));
  CHECK(client.message().startsWith("MAN falhou. QVE copiado."));
  CHECK(client.message().contains("incompleta ou danificada"));
  CHECK(reading(client.m_current).toObject().value("value") == "398 V");
  CHECK(client.m_current.value("payload").toObject().value("qve_copy").toObject()
            .value("source_report_id") == sourceId);

  // Two different failures must both be available in the operation details.
  client.copyMeasurementsFrom(sourceId);
  client.copyQveFrom(sourceId);
  CHECK(client.queuedCopyGroup() == "QVE");
  catalogue(4, "closed", owner);
  CHECK(wait(client));
  CHECK(client.message().startsWith("Falha QVE/MAN."));
  CHECK(client.message().contains("incompleta ou danificada"));
  CHECK(client.message().contains("Sincronize o report de origem"));
  CHECK(client.flushEdits());
  client.loadUser();
  CHECK(!client.localSaveError());
  CHECK(reading(client.m_reports.value(targetId).toObject()).toObject().value("value") == "398 V");
  return true;
 }

 static bool run(Lem &c,const QString &root,const QString &clip){
  CHECK(remoteSourceReload(root + "/remote"));
  CHECK(damagedSource(root + "/damaged"));
  c.demo();c.m_server="https://unused.invalid";c.m_token="do-not-request-network";
  const auto sourceId=c.m_current["id"].toString();
  c.answer("QVE.01","OK","Local cached QVE");
  c.answer("MAN.11", "300", "");
  c.answer("MAN.20", "100 Ω", "Ângela · ligação à terra / earth");
  for(int i=4;i<=10;++i)c.answer(QString("MAN.%1").arg(i,2,10,QChar('0')),i<7?"400 V":"230 V","cached reading");
  QImage image(50,40,QImage::Format_RGB32);image.fill(Qt::cyan);const auto path=root+"/image.png";CHECK(image.save(path));
  c.attach("QVE.01",QUrl::fromLocalFile(path));c.attach("QVE.04",QUrl::fromLocalFile(clip));c.attach("MAN.04",QUrl::fromLocalFile(path));
  c.attach("MAN.20", QUrl::fromLocalFile(path));
  CHECK(c.flushEdits());auto source=c.m_current;source["dirty"]=false;
  c.m_reports[sourceId]=source;
  auto second=c.m_chargers[0].toObject();second["id"]="second";second["external_id"]="PCVE-DEMO-010";c.m_chargers.append(second);
  auto third=second;third["id"]="third";third["external_id"]="PCVE-DEMO-009";c.m_chargers.append(third);
  auto measurementSource=source;measurementSource["id"]="measurement-source";measurementSource["charger_id"]="third";
  c.m_reports["measurement-source"]=measurementSource;
  c.openReport("second");const auto targetId=c.m_current["id"].toString();
  CHECK(c.measurementCopySources().first().toMap()["id"] == "measurement-source");
  CHECK(c.qveCopySources().first().toMap()["id"] == "measurement-source");
  c.answer("MAN.11", "1000", "");
  CHECK(c.m_current["_defer_photo_sync"].toBool());
  c.startSync(false);
  CHECK(!c.syncing());
  c.answer("MAN.01","Software stays","");c.answer("MAN.18","120 Ω","");
  c.m_photoBatchReport = targetId;
  c.copyQveFrom(sourceId);
  CHECK(c.message().contains("repita a cópia"));
  CHECK(c.copyingGroup().isEmpty() && c.queuedCopyGroup().isEmpty());
  c.m_photoBatchReport.clear();
  c.copyQveFrom(sourceId);CHECK(!c.busy()&&c.copyingGroup()=="QVE");
  c.copyMeasurementsFrom("measurement-source");
  CHECK(c.queuedCopyGroup() == "MAN" && c.copyLocksCheckpoint(targetId, "MAN.04"));
  CHECK(!c.copyLocksCheckpoint(sourceId, "MAN.04") && !c.copyLocksCheckpoint(targetId, "EST.07"));
  const auto beforeQueuedEdit = c.m_current;
  c.answer("MAN.04", "398 V", "Medição posterior / newer reading");
  c.attach("MAN.04", QUrl::fromLocalFile(path));
  CHECK(c.m_current == beforeQueuedEdit);
  c.copyMeasurementsFrom(sourceId);
  CHECK(c.m_pendingCopySource == "measurement-source");
  c.answer("EST.07","OK","Edited while copying QVE");
  c.answer("QVE.02","NOK","Must be ignored while target group is locked");
  CHECK(!c.m_current["payload"].toObject()["answers"].toObject().contains("QVE.02"));
  c.openReport("demo-charger",sourceId);CHECK(c.m_current["id"].toString()==targetId);
  c.finish();CHECK(c.m_current["status"]=="draft");
  // Exercise the exact interval between the first journal commit and the
  // queued copy. Exiting here must not create an idle or editable gap.
  bool left = false, locked = false;
  const auto connection = QObject::connect(&c, &Lem::changed, &c, [&] {
   if (left || !c.m_current.value("payload").toObject().contains("qve_copy")) return;
   left = true;
   locked = c.copyLocksCheckpoint(targetId, "MAN.04") && !c.openReport("demo-charger", sourceId);
   c.reportSyncBoundary();
  });
  CHECK(wait(c));
  QObject::disconnect(connection);
  CHECK(left && locked);
  CHECK(!c.m_current.value("_defer_photo_sync").toBool());
  CHECK(c.m_autoSync.isActive() && c.needsTransferService());
  CHECK(!c.copyLocksCheckpoint(targetId, "MAN.04") && !c.m_releaseCopyOnExit);
  CHECK(c.m_current["payload"].toObject()["answers"].toObject()["EST.07"].toObject()["notes"]=="Edited while copying QVE");
  CHECK(c.m_current["payload"].toObject()["answers"].toObject()["QVE.01"].toObject()["notes"]=="Local cached QVE");
  CHECK(c.m_current["payload"].toObject()["measurement_copy"].toObject()["source_report_id"]=="measurement-source");
  CHECK(c.m_transfers.isEmpty()); // clean cached source must never be fetched over HTTP
  c.copyMeasurementsFrom(sourceId);CHECK(!c.busy()&&c.copyingGroup()=="MAN");
  c.reportSyncBoundary();
  CHECK(c.copyLocksCheckpoint(targetId, "MAN.20"));
  c.answer("MAN.20", "1 Ω", "Locked while copying");
  c.answer("MAN.18","NOK","Earth test failed");c.answer("MAN.04","999 V","Must be ignored");c.answer("QVE.02","OK","Edited while copying measurements");
  CHECK(wait(c));
  CHECK(c.m_current.value("_defer_photo_sync").toBool()); // New edits after the exit stay held.
  c.reportSyncBoundary();
  CHECK(!c.m_current.value("_defer_photo_sync").toBool());
  const auto a=c.m_current["payload"].toObject()["answers"].toObject();
  CHECK(a["MAN.04"].toObject()["value"]=="400 V");CHECK(a["MAN.10"].toObject()["notes"]=="cached reading");
  CHECK(a["MAN.01"].toObject()["value"]=="Software stays"&&a["MAN.18"].toObject()["value"]=="NOK");
  CHECK(a["QVE.02"].toObject()["notes"]=="Edited while copying measurements");
  CHECK(c.m_current["payload"].toObject()["measurement_copy"].toObject()["source_report_id"]==sourceId);
  CHECK(a["MAN.20"].toObject()["value"] == "100 Ω");
  CHECK(a["MAN.20"].toObject()["notes"] == "Ângela · ligação à terra / earth");
  CHECK(a["MAN.20"].toObject()["assessment"] == "NOK");
  CHECK(source["payload"].toObject()["answers"].toObject()["MAN.20"].toObject()["assessment"] == "OK");
  CHECK(c.m_current["photos"].toArray().size()==4);
  CHECK(c.m_current["photos"].toArray().last().toObject()["checkpoint"] == "MAN.20");
  for(auto target:c.m_current["photos"].toArray())for(auto original:source["photos"].toArray())CHECK(target.toObject()["id"]!=original.toObject()["id"]);
  CHECK(c.m_reports[sourceId].toObject()["payload"]==source["payload"]);

  // A moved question keeps its copy membership and evidence. A form without
  // that question must not silently clear the populated target group.
  auto changed = source;
  auto schema = changed["template"].toObject();
  auto sections = schema["sections"].toArray();
  QJsonObject moved;
  for (qsizetype i = 0; i < sections.size(); ++i) {
      auto section = sections[i].toObject();
      auto items = section["items"].toArray();
      for (qsizetype j = 0; j < items.size(); ++j) {
          if (items[j].toObject()["id"] != "MAN.04") continue;
          moved = items.takeAt(j).toObject();
          section["items"] = items;
          sections[i] = section;
          break;
      }
  }
  CHECK(moved["copy_group"] == "MAN");
  schema["sections"] = sections;
  changed["template"] = schema;
  c.m_reports[sourceId] = changed;
  CHECK(c.flushEdits());
  const auto beforeCopy = c.m_current;
  c.copyMeasurementsFrom(sourceId);
  CHECK(wait(c));
  CHECK(c.m_current == beforeCopy);

  moved["display_code"] = "ALT.99";
  auto first = sections.first().toObject();
  auto firstItems = first["items"].toArray();
  firstItems.append(moved);
  first["items"] = firstItems;
  sections[0] = first;
  schema["sections"] = sections;
  changed["template"] = schema;
  c.m_reports[sourceId] = changed;
  c.copyMeasurementsFrom(sourceId);
  CHECK(wait(c));
  CHECK(c.m_current["payload"].toObject()["answers"].toObject()["MAN.04"].toObject()["value"] == "400 V");
  CHECK(c.m_current["photos"].toArray().at(2).toObject()["checkpoint"] == "MAN.04");
  CHECK(c.m_current["photos"].toArray().last().toObject()["checkpoint"] == "MAN.20");

  auto legacy = source;
  schema = legacy["template"].toObject();
  schema["version"] = 7;
  auto legacySections = schema["sections"].toArray();
  for (qsizetype i = 0; i < legacySections.size(); ++i) {
      auto section = legacySections[i].toObject();
      auto items = section["items"].toArray();
      for (qsizetype j = 0; j < items.size(); ++j) {
          auto item = items[j].toObject();
          item.remove("copy_group");
          item.remove("display_code");
          items[j] = item;
      }
      section["items"] = items;
      legacySections[i] = section;
  }
  schema["sections"] = legacySections;
  legacy["template"] = schema;
  auto payload = legacy["payload"].toObject();
  auto readings = payload["answers"].toObject();
  readings["MAN.18"] = QJsonObject{{"value", "20 Ω"}, {"notes", "Terra"}};
  readings["MAN.20"] = QJsonObject{{"value", "NOK"}, {"notes", "Apertos"}};
  payload["answers"] = readings;
  legacy["payload"] = payload;
  auto photos = legacy["photos"].toArray();
  auto earth = photos.last().toObject();
  earth["checkpoint"] = "MAN.18";
  photos.append(earth);
  legacy["photos"] = photos;
  c.m_reports[sourceId] = legacy;
  c.copyMeasurementsFrom(sourceId);
  CHECK(wait(c));
  CHECK(c.m_current["payload"].toObject()["answers"].toObject()["MAN.20"].toObject()["value"] == "20 Ω");
  CHECK(c.m_current["photos"].toArray().size() == 4);
  CHECK(c.m_current["photos"].toArray().last().toObject()["checkpoint"] == "MAN.20");
  CHECK(c.m_reports[sourceId].toObject()["payload"] == legacy["payload"]);
  QFile bad(root+"/bad.png");CHECK(bad.open(QIODevice::WriteOnly));bad.write("invalid");bad.close();
  c.attachMany("EST.01",{QUrl::fromLocalFile(path),QUrl::fromLocalFile(bad.fileName()),QUrl::fromLocalFile(path),QUrl::fromLocalFile(clip)});
  CHECK(c.attachingFiles()&&!c.busy());c.answer("EST.03","Still editable during batch","");
  CHECK(wait(c));CHECK(c.m_attachDone==3&&c.m_attachFailed==1);CHECK(c.m_current["photos"].toArray().size()==7);
  CHECK(c.m_current["payload"].toObject()["answers"].toObject()["EST.03"].toObject()["value"]=="Still editable during batch");
  CHECK(catalogueProtection(c, source, root));
  c.m_token.clear();c.m_autoSync.stop();
  qInfo()<<"PASS: clean local QVE preferred, independent editing, measurement subset/evidence copy, source isolation, multi-file batch with invalid file";
  return true;
 }
};
int main(int argc,char **argv){QGuiApplication app(argc,argv);app.setApplicationVersion("0.3.0");QTemporaryDir root;Lem c(root.path());return LemReviewTest::run(c,root.path(),argc>1?QString::fromLocal8Bit(argv[1]):QString())?0:1;}
