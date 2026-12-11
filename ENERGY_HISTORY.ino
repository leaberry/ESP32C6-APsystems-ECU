/*
 * Low-wear energy accounting.
 *
 * Poll deltas update RAM only. One finalized record is appended to SPIFFS per
 * local day, at the local calendar rollover. An administrator can explicitly
 * checkpoint today's totals before shutdown. The current day's 24 hourly
 * buckets deliberately remain volatile to avoid frequent flash writes.
 */

static const char ENERGY_HISTORY_FILE[] = "/energy-days.bin";
static const char ENERGY_TODAY_CHECKPOINT_FILE[] = "/energy-today.bin";
static const char ENERGY_HISTORY_RESTORE_FILE[] = "/energy-restore.tmp";
static const char ENERGY_HISTORY_PREVIOUS_FILE[] = "/energy-days.previous";
static const uint32_t ENERGY_RECORD_MAGIC = 0x41505345UL; // "APSE"

struct __attribute__((packed)) EnergyDayRecord {
  uint32_t magic;
  uint32_t dateKey; // YYYYMMDD
  uint32_t wh[YC600_MAX_NUMBER_OF_INVERTERS];
  uint32_t crc;
};

static uint64_t energyPersistedWh[YC600_MAX_NUMBER_OF_INVERTERS] = {};
static uint32_t energyTodayWh[YC600_MAX_NUMBER_OF_INVERTERS] = {};
static uint32_t energyHourlyWh[YC600_MAX_NUMBER_OF_INVERTERS][24] = {};
static float energyFractionWh[YC600_MAX_NUMBER_OF_INVERTERS] = {};
static uint32_t energyDateKey = 0;
static uint32_t energyLastPersistedDateKey = 0;
static EnergyDayRecord energyPending[7] = {};
static uint8_t energyPendingCount = 0;
static uint32_t energyRetryAt = 0;
static bool energyJournalReady = false;
static File energyRestoreUploadFile;
static bool energyRestoreUploadStarted = false;
static bool energyRestoreUploadFailed = false;
static String energyRestoreUploadError;

struct DailyInverterStats {
  uint32_t samples = 0;
  uint32_t runtimeSeconds = 0;
  time_t firstOutput = 0;
  time_t lastOutput = 0;
  time_t lastSample = 0;
  bool previousSampleProducing = false;
  bool hasTemperature = false;
  bool hasVoltage = false;
  bool hasPower = false;
  float minimumTemperature = 0;
  float maximumTemperature = 0;
  float minimumVoltage = 0;
  float maximumVoltage = 0;
  float peakPower = 0;
  time_t minimumTemperatureTime = 0;
  time_t maximumTemperatureTime = 0;
  time_t minimumVoltageTime = 0;
  time_t maximumVoltageTime = 0;
  time_t peakPowerTime = 0;
};

static DailyInverterStats energyDailyStats[YC600_MAX_NUMBER_OF_INVERTERS] = {};

static void energyResetDailyStats() {
  for (auto &stats : energyDailyStats) stats = DailyInverterStats{};
}

void energyResetInverterState(uint8_t which) {
  if (which >= YC600_MAX_NUMBER_OF_INVERTERS) return;
  energyPersistedWh[which] = 0;
  energyTodayWh[which] = 0;
  memset(energyHourlyWh[which], 0, sizeof(energyHourlyWh[which]));
  energyFractionWh[which] = 0;
  energyDailyStats[which] = DailyInverterStats();
}

void energyMoveInverterState(uint8_t destination, uint8_t source) {
  if (destination >= YC600_MAX_NUMBER_OF_INVERTERS ||
      source >= YC600_MAX_NUMBER_OF_INVERTERS || destination == source) return;
  energyPersistedWh[destination] = energyPersistedWh[source];
  energyTodayWh[destination] = energyTodayWh[source];
  memcpy(energyHourlyWh[destination], energyHourlyWh[source],
         sizeof(energyHourlyWh[destination]));
  energyFractionWh[destination] = energyFractionWh[source];
  energyDailyStats[destination] = energyDailyStats[source];
  energyResetInverterState(source);
}

static uint32_t energyCrc32(const uint8_t *data, size_t length) {
  uint32_t crc = 0xFFFFFFFFUL;
  while (length--) {
    crc ^= *data++;
    for (uint8_t bit = 0; bit < 8; ++bit)
      crc = (crc >> 1) ^ (0xEDB88320UL & (uint32_t)-(int32_t)(crc & 1));
  }
  return ~crc;
}

static uint32_t energyLocalDateKey() {
  const time_t current = ecuNow();
  if (!timeRetrieved || ecuYear(current) < 2020) return 0;
  return (uint32_t)ecuYear(current) * 10000UL +
      (uint32_t)ecuMonth(current) * 100UL + ecuDay(current);
}

static bool energyValidRecord(const EnergyDayRecord &record) {
  if (record.magic != ENERGY_RECORD_MAGIC || record.dateKey < 20200101UL ||
      record.dateKey > 20991231UL) return false;
  const unsigned year = record.dateKey / 10000;
  const unsigned month = record.dateKey / 100 % 100, day = record.dateKey % 100;
  static const unsigned days[] = {0,31,28,31,30,31,30,31,31,30,31,30,31};
  // The accepted year range ends before the 2100 exception.
  if (!month || month > 12 || !day || day > days[month] + (month == 2 && year % 4 == 0)) return false;
  return record.crc == energyCrc32((const uint8_t *)&record,
                                   offsetof(EnergyDayRecord, crc));
}

static bool energyScan(const char *path, size_t &validBytes, uint32_t &last) {
  File input = SPIFFS.open(path, "r");
  validBytes = last = 0;
  if (!input) return false;
  const size_t size = input.size();
  EnergyDayRecord row;
  while (size - validBytes >= sizeof(row)) {
    if (input.read((uint8_t *)&row, sizeof(row)) != sizeof(row) ||
        !energyValidRecord(row) || row.dateKey <= last) return false;
    validBytes += sizeof(row);
    last = row.dateKey;
  }
  return true;
}

// Repair only an incomplete tail. Never discard a full record on a read
// error. Keep the original bytes until the replacement is verified.
static bool energyRepairTail(size_t prefix) {
  const char *temp = "/energy-repair.tmp";
  const char *damaged = "/energy-damaged.bin";
  File input = SPIFFS.open(ENERGY_HISTORY_FILE, "r");
  File output = SPIFFS.open(temp, "w");
  if (!input || !output) return false;
  EnergyDayRecord row;
  for (size_t pos = 0; pos < prefix; pos += sizeof(row)) {
    if (input.read((uint8_t *)&row, sizeof(row)) != sizeof(row) ||
        !energyValidRecord(row) || output.write((uint8_t *)&row, sizeof(row)) != sizeof(row))
      return false;
  }
  input.close();
  output.close();
  size_t verified;
  uint32_t last;
  if (!energyScan(temp, verified, last) || verified != prefix) return false;
  if (SPIFFS.exists(damaged) && !SPIFFS.remove(damaged)) return false;
  if (!SPIFFS.rename(ENERGY_HISTORY_FILE, damaged)) return false;
  if (SPIFFS.rename(temp, ENERGY_HISTORY_FILE)) return true;
  SPIFFS.rename(damaged, ENERGY_HISTORY_FILE);
  return false;
}

static bool energyRecoverJournal() {
  size_t bytes;
  uint32_t last;
  if (!SPIFFS.exists(ENERGY_HISTORY_FILE)) {
    if (SPIFFS.exists(ENERGY_HISTORY_PREVIOUS_FILE)) {
      if (!energyScan(ENERGY_HISTORY_PREVIOUS_FILE, bytes, last) ||
          !SPIFFS.rename(ENERGY_HISTORY_PREVIOUS_FILE, ENERGY_HISTORY_FILE)) return false;
    } else if (SPIFFS.exists("/energy-repair.tmp") && SPIFFS.exists("/energy-damaged.bin")) {
      if (!SPIFFS.rename("/energy-damaged.bin", ENERGY_HISTORY_FILE)) return false;
    } else return true;
  }
  if (!energyScan(ENERGY_HISTORY_FILE, bytes, last)) return false;
  File file = SPIFFS.open(ENERGY_HISTORY_FILE, "r");
  if (!file) return false;
  bool complete = file.size() == bytes;
  file.close();
  return complete || energyRepairTail(bytes);
}

static bool energyAppendRecord(const EnergyDayRecord &record) {
  if (!energyJournalReady) return false;
  if (SPIFFS.exists(ENERGY_HISTORY_FILE)) {
    size_t bytes;
    uint32_t last;
    if (!energyScan(ENERGY_HISTORY_FILE, bytes, last)) return false;
    File file = SPIFFS.open(ENERGY_HISTORY_FILE, "r");
    if (!file) return false;
    bool complete = file.size() == bytes;
    file.close();
    if (!complete && !energyRepairTail(bytes)) return false;
    if (last >= record.dateKey) return last == record.dateKey;
  }
  File history = SPIFFS.open(ENERGY_HISTORY_FILE, FILE_APPEND);
  if (!history) return false;
  bool written = history.write((const uint8_t *)&record, sizeof(record)) == sizeof(record);
  history.close();
  size_t bytes;
  uint32_t last;
  return written && energyScan(ENERGY_HISTORY_FILE, bytes, last) && last == record.dateKey;
}

static void energyLoadCheckpoint() {
  if (!energyDateKey) return;
  File checkpoint = SPIFFS.open(ENERGY_TODAY_CHECKPOINT_FILE, "r");
  if (!checkpoint) return;
  EnergyDayRecord record = {};
  bool valid = checkpoint.read((uint8_t *)&record, sizeof(record)) ==
      sizeof(record) && energyValidRecord(record);
  checkpoint.close();
  if (valid && record.dateKey == energyDateKey &&
      record.dateKey != energyLastPersistedDateKey) {
    // Any RAM accumulated while waiting for a valid network clock is newer
    // than the saved shutdown snapshot and is added to it.
    for (uint8_t i = 0; i < YC600_MAX_NUMBER_OF_INVERTERS; ++i)
      energyTodayWh[i] += record.wh[i];
    consoleOut("energy history: restored current-day checkpoint " +
               String(record.dateKey));
  } else if (valid && record.dateKey < energyDateKey &&
             record.dateKey > energyLastPersistedDateKey &&
             energyAppendRecord(record)) {
    for (uint8_t i = 0; i < YC600_MAX_NUMBER_OF_INVERTERS; ++i)
      energyPersistedWh[i] += record.wh[i];
    energyLastPersistedDateKey = record.dateKey;
    consoleOut("energy history: finalized shutdown checkpoint " +
               String(record.dateKey));
    SPIFFS.remove(ENERGY_TODAY_CHECKPOINT_FILE);
  } else if (!valid || record.dateKey <= energyLastPersistedDateKey ||
             record.dateKey > energyDateKey) {
    consoleOut(F("energy history: removed stale or invalid current-day checkpoint"));
    SPIFFS.remove(ENERGY_TODAY_CHECKPOINT_FILE);
  }
}

void energyHistoryBegin() {
  energyPendingCount = 0;
  energyRetryAt = 0;
  energyJournalReady = energyRecoverJournal();
  if (!energyJournalReady) consoleOut(F("Journal recovery failed. Further appends paused."));
  memset(energyPersistedWh, 0, sizeof(energyPersistedWh));
  memset(energyTodayWh, 0, sizeof(energyTodayWh));
  memset(energyHourlyWh, 0, sizeof(energyHourlyWh));
  memset(energyFractionWh, 0, sizeof(energyFractionWh));
  energyLastPersistedDateKey = 0;
  energyResetDailyStats();
  File history = SPIFFS.open(ENERGY_HISTORY_FILE, "r");
  if (history) {
    EnergyDayRecord record = {};
    while (history.read((uint8_t *)&record, sizeof(record)) == sizeof(record)) {
      if (!energyValidRecord(record)) {
        consoleOut(F("energy history: ignoring invalid/truncated record"));
        break;
      }
      for (uint8_t i = 0; i < YC600_MAX_NUMBER_OF_INVERTERS; ++i)
        energyPersistedWh[i] += record.wh[i];
      energyLastPersistedDateKey = record.dateKey;
    }
    history.close();
  }
  energyDateKey = energyLocalDateKey();
  if (energyDateKey <= energyLastPersistedDateKey) energyDateKey = 0;
  // A user-requested current-day checkpoint survives an orderly shutdown
  // without pretending the day has ended. If the ECU was off across midnight,
  // promote that last snapshot to the finalized journal before starting today.
  energyLoadCheckpoint();
}

void energyRecordDelta(uint8_t which, float deltaWh) {
  if (which >= YC600_MAX_NUMBER_OF_INVERTERS || !isfinite(deltaWh) || deltaWh <= 0)
    return;

  // Reject an impossible single-sample jump. This protects lifetime history
  // from corrupt telemetry while remaining well above any supported unit.
  if (deltaWh > 10000.0f) {
    consoleOut("energy history: rejected implausible delta " + String(deltaWh));
    return;
  }

  haEnergyCredit(which, deltaWh);
  uint32_t today = energyLocalDateKey();
  if (today > energyLastPersistedDateKey && !energyDateKey) {
    energyDateKey = today;
    energyLoadCheckpoint();
  }
  energyFractionWh[which] += deltaWh;
  uint32_t wholeWh = (uint32_t)floorf(energyFractionWh[which]);
  if (!wholeWh) return;
  energyFractionWh[which] -= wholeWh;
  energyTodayWh[which] += wholeWh;
  const int currentHour = ecuHour(ecuNow());
  if (timeRetrieved && currentHour < 24) energyHourlyWh[which][currentHour] += wholeWh;
}

static void energyFlushPending() {
  if (!energyPendingCount || (energyRetryAt && (int32_t)(millis() - energyRetryAt) < 0)) return;
  const EnergyDayRecord &record = energyPending[0];
  if (!energyAppendRecord(record)) {
    energyRetryAt = millis() + 60000;
    consoleOut(F("Daily journal unavailable. Completed totals retained in RAM."));
    return;
  }
  energyRetryAt = 0;
  for (uint8_t i = 0; i < YC600_MAX_NUMBER_OF_INVERTERS; ++i)
    energyPersistedWh[i] += record.wh[i];
  energyLastPersistedDateKey = record.dateKey;
  File checkpoint = SPIFFS.open(ENERGY_TODAY_CHECKPOINT_FILE, "r");
  EnergyDayRecord saved;
  if (checkpoint && checkpoint.read((uint8_t *)&saved, sizeof(saved)) == sizeof(saved) &&
      energyValidRecord(saved) && saved.dateKey <= record.dateKey) {
    checkpoint.close();
    SPIFFS.remove(ENERGY_TODAY_CHECKPOINT_FILE);
  }
  --energyPendingCount;
  memmove(energyPending, energyPending + 1, energyPendingCount * sizeof(record));
}

bool energyFinalizeDay() {
  if (!energyDateKey || energyLastPersistedDateKey == energyDateKey ||
      energyPendingCount == sizeof(energyPending) / sizeof(energyPending[0])) return false;
  EnergyDayRecord &record = energyPending[energyPendingCount++];
  record.magic = ENERGY_RECORD_MAGIC;
  record.dateKey = energyDateKey;
  memcpy(record.wh, energyTodayWh, sizeof(record.wh));
  record.crc = energyCrc32((const uint8_t *)&record, offsetof(EnergyDayRecord, crc));
  energyFlushPending();
  return true;
}

bool energySaveTodayCheckpoint(String &message) {
  if (!energyDateKey || !timeRetrieved) {
    message = F("The ECU clock is not valid yet, so today's record cannot be dated safely.");
    return false;
  }
  bool hasEnergy = false;
  EnergyDayRecord record = {};
  record.magic = ENERGY_RECORD_MAGIC;
  record.dateKey = energyDateKey;
  memcpy(record.wh, energyTodayWh, sizeof(record.wh));
  for (uint8_t i = 0; i < YC600_MAX_NUMBER_OF_INVERTERS; ++i)
    hasEnergy = hasEnergy || record.wh[i] > 0;
  if (!hasEnergy) {
    message = F("There is no current-day production to save.");
    return false;
  }
  record.crc = energyCrc32((const uint8_t *)&record,
                           offsetof(EnergyDayRecord, crc));
  File checkpoint = SPIFFS.open(ENERGY_TODAY_CHECKPOINT_FILE, "w");
  if (!checkpoint) {
    message = F("The current-day checkpoint file could not be opened.");
    return false;
  }
  bool written = checkpoint.write((const uint8_t *)&record, sizeof(record)) ==
      sizeof(record);
  checkpoint.flush();
  checkpoint.close();
  if (!written) {
    message = F("The current-day checkpoint could not be written completely.");
    return false;
  }
  uint64_t total = 0;
  for (uint8_t i = 0; i < inverterCount; ++i) total += record.wh[i];
  consoleOut("energy history: saved current-day checkpoint " +
             String(record.dateKey) + " total_wh=" + String((uint32_t)total));
  message = "Saved " + String((uint32_t)total) +
      F(" Wh for the current day. It will be restored after shutdown and finalized at the next local-day rollover.");
  return true;
}

void energyHistoryLoop() {
  energyFlushPending();
  uint32_t today = energyLocalDateKey();
  // A corrected clock may revisit a finalized date. Keep accumulating in
  // the open day, or hold undated production until the first new date.
  if (today <= energyLastPersistedDateKey || today < energyDateKey) return;
  if (!energyDateKey) {
    energyDateKey = today;
    energyLoadCheckpoint();
    return;
  }
  if (today != energyDateKey) {
    bool hasEnergy = false;
    for (uint8_t i = 0; i < YC600_MAX_NUMBER_OF_INVERTERS; ++i)
      hasEnergy = hasEnergy || energyTodayWh[i] > 0;
    // Keep the next day's samples separate during a storage outage.
    if (hasEnergy && !energyFinalizeDay()) return;
    memset(energyTodayWh, 0, sizeof(energyTodayWh));
    memset(energyHourlyWh, 0, sizeof(energyHourlyWh));
    memset(energyFractionWh, 0, sizeof(energyFractionWh));
    energyResetDailyStats();
    energyDateKey = today;
  }
}

void energyRecordTelemetry(uint8_t which) {
  graphRecord(which);
  if (which >= YC600_MAX_NUMBER_OF_INVERTERS || !timeRetrieved ||
      energyLocalDateKey() != energyDateKey) return;

  DailyInverterStats &stats = energyDailyStats[which];
  const time_t sampleTime = ecuNow();
  const float power = Inv_Data[which].pw_total;
  const float temperature = Inv_Data[which].heath;
  const float voltage = Inv_Data[which].acv;
  const bool producing = isfinite(power) && power >= 1.0f;

  ++stats.samples;
  if (producing) {
    if (!stats.firstOutput) stats.firstOutput = sampleTime;
    stats.lastOutput = sampleTime;
    if (stats.previousSampleProducing && stats.lastSample && sampleTime > stats.lastSample) {
      uint32_t elapsed = (uint32_t)(sampleTime - stats.lastSample);
      // Do not turn a long communications outage into fictitious runtime.
      uint32_t maximumGap = pollIntervalSeconds * 2UL + 10UL;
      if (maximumGap < 60UL) maximumGap = 60UL;
      if (elapsed <= maximumGap) stats.runtimeSeconds += elapsed;
    }
  }
  stats.previousSampleProducing = producing;
  stats.lastSample = sampleTime;

  if (isfinite(power) && power >= 0.0f && power < 10000.0f &&
      (!stats.hasPower || power > stats.peakPower)) {
    stats.hasPower = true;
    stats.peakPower = power;
    stats.peakPowerTime = sampleTime;
  }
  if (isfinite(temperature) && temperature > -60.0f && temperature < 180.0f) {
    if (!stats.hasTemperature || temperature < stats.minimumTemperature) {
      stats.minimumTemperature = temperature;
      stats.minimumTemperatureTime = sampleTime;
    }
    if (!stats.hasTemperature || temperature > stats.maximumTemperature) {
      stats.maximumTemperature = temperature;
      stats.maximumTemperatureTime = sampleTime;
    }
    stats.hasTemperature = true;
  }
  if (isfinite(voltage) && voltage > 50.0f && voltage < 350.0f) {
    if (!stats.hasVoltage || voltage < stats.minimumVoltage) {
      stats.minimumVoltage = voltage;
      stats.minimumVoltageTime = sampleTime;
    }
    if (!stats.hasVoltage || voltage > stats.maximumVoltage) {
      stats.maximumVoltage = voltage;
      stats.maximumVoltageTime = sampleTime;
    }
    stats.hasVoltage = true;
  }
}

static String energyStatsTime(time_t value) {
  if (!value) return String();
  char text[24];
  snprintf(text, sizeof(text), "%04d-%02d-%02d %02d:%02d:%02d",
           ecuYear(value), ecuMonth(value), ecuDay(value), ecuHour(value), ecuMinute(value), ecuSecond(value));
  return String(text);
}

void energyPopulateDailyStatsJson(JsonObject target, uint8_t which) {
  if (which >= YC600_MAX_NUMBER_OF_INVERTERS) return;
  const DailyInverterStats &stats = energyDailyStats[which];
  uint32_t runtime = stats.runtimeSeconds;
  const time_t current = ecuNow();
  if (stats.previousSampleProducing && stats.lastSample && current > stats.lastSample) {
    uint32_t ongoing = (uint32_t)(current - stats.lastSample);
    uint32_t maximumGap = pollIntervalSeconds * 2UL + 10UL;
    if (maximumGap < 60UL) maximumGap = 60UL;
    runtime += min(ongoing, maximumGap);
  }
  target["date"] = energyDateKey;
  target["samples"] = stats.samples;
  target["runtime_seconds"] = runtime;
  target["first_output"] = energyStatsTime(stats.firstOutput);
  target["last_output"] = energyStatsTime(stats.lastOutput);
  if (stats.hasPower) {
    target["peak_power_w"] = round1(stats.peakPower);
    target["peak_power_time"] = energyStatsTime(stats.peakPowerTime);
  }
  if (stats.hasTemperature) {
    target["minimum_temperature_c"] = round1(stats.minimumTemperature);
    target["minimum_temperature_time"] = energyStatsTime(stats.minimumTemperatureTime);
    target["maximum_temperature_c"] = round1(stats.maximumTemperature);
    target["maximum_temperature_time"] = energyStatsTime(stats.maximumTemperatureTime);
  }
  if (stats.hasVoltage) {
    target["minimum_voltage_v"] = round1(stats.minimumVoltage);
    target["minimum_voltage_time"] = energyStatsTime(stats.minimumVoltageTime);
    target["maximum_voltage_v"] = round1(stats.maximumVoltage);
    target["maximum_voltage_time"] = energyStatsTime(stats.maximumVoltageTime);
  }
}

uint64_t energyLifetimeWhFor(uint8_t which) {
  if (which >= YC600_MAX_NUMBER_OF_INVERTERS) return 0;
  // If persistence succeeds immediately before a rollover, avoid counting the
  // still-resident RAM value a second time.
  uint64_t pending = 0;
  for (uint8_t i = 0; i < energyPendingCount; ++i) pending += energyPending[i].wh[which];
  return energyPersistedWh[which] + pending +
      (energyDateKey && energyLastPersistedDateKey == energyDateKey ? 0 : energyTodayWh[which]);
}

uint32_t energyTodayWhFor(uint8_t which) {
  return which < YC600_MAX_NUMBER_OF_INVERTERS ? energyTodayWh[which] : 0;
}

uint32_t energyHourWhFor(uint8_t which, uint8_t hourIndex) {
  if (which >= YC600_MAX_NUMBER_OF_INVERTERS || hourIndex >= 24) return 0;
  return energyHourlyWh[which][hourIndex];
}

void energySendHourlyJson(AsyncWebServerRequest *request, int inverter) {
  if (inverter >= inverterCount || inverter < -1) {
    request->send(404, "text/plain", "unknown inverter");
    return;
  }
  AsyncResponseStream *response = request->beginResponseStream("application/json");
  response->print(F("{\"inverter\":"));
  response->print(inverter);
  response->print(F(",\"date\":"));
  response->print(energyDateKey);
  response->print(F(",\"today_wh\":"));
  uint64_t todayTotal = 0;
  if (inverter < 0) {
    for (uint8_t i = 0; i < inverterCount; ++i) todayTotal += energyTodayWhFor(i);
  } else {
    todayTotal = energyTodayWhFor(inverter);
  }
  response->print((uint32_t)min<uint64_t>(todayTotal, UINT32_MAX));
  response->print(F(",\"hourly_wh\":["));
  for (uint8_t hourIndex = 0; hourIndex < 24; ++hourIndex) {
    if (hourIndex) response->print(',');
    uint64_t value = 0;
    if (inverter < 0) {
      for (uint8_t i = 0; i < inverterCount; ++i)
        value += energyHourWhFor(i, hourIndex);
    } else {
      value = energyHourWhFor(inverter, hourIndex);
    }
    response->print((uint32_t)min<uint64_t>(value, UINT32_MAX));
  }
  response->print(F("]}"));
  response->addHeader("Cache-Control", "no-store");
  request->send(response);
}

void energySendDailyHistoryJson(AsyncWebServerRequest *request, uint16_t limit) {
  limit = constrain(limit, 1, 365);
  AsyncResponseStream *response = request->beginResponseStream("application/json");
  response->print(F("{\"inverter_count\":"));
  response->print(inverterCount);
  response->print(F(",\"days\":["));

  File history = SPIFFS.open(ENERGY_HISTORY_FILE, "r");
  bool first = true;
  if (history) {
    size_t recordCount = history.size() / sizeof(EnergyDayRecord);
    size_t firstRecord = recordCount > limit ? recordCount - limit : 0;
    history.seek(firstRecord * sizeof(EnergyDayRecord), SeekSet);
    EnergyDayRecord record = {};
    while (history.read((uint8_t *)&record, sizeof(record)) == sizeof(record)) {
      if (!energyValidRecord(record)) break;
      if (!first) response->print(',');
      first = false;
      response->print(F("{\"date\":"));
      response->print(record.dateKey);
      response->print(F(",\"wh\":["));
      uint64_t total = 0;
      for (uint8_t i = 0; i < inverterCount; ++i) {
        if (i) response->print(',');
        response->print(record.wh[i]);
        total += record.wh[i];
      }
      response->print(F("],\"total_wh\":"));
      response->print((uint32_t)min<uint64_t>(total, UINT32_MAX));
      response->print('}');
    }
    history.close();
  }

  response->print(F("],\"today\":{\"date\":"));
  response->print(energyDateKey);
  response->print(F(",\"wh\":["));
  uint64_t todayTotal = 0;
  for (uint8_t i = 0; i < inverterCount; ++i) {
    if (i) response->print(',');
    uint32_t wh = energyTodayWhFor(i);
    response->print(wh);
    todayTotal += wh;
  }
  response->print(F("],\"total_wh\":"));
  response->print((uint32_t)min<uint64_t>(todayTotal, UINT32_MAX));
  response->print(F("}}"));
  response->addHeader("Cache-Control", "no-store");
  request->send(response);
}

void energySendHistoryCsv(AsyncWebServerRequest *request) {
  File history = SPIFFS.open(ENERGY_HISTORY_FILE, "r");
  const uint8_t count = inverterCount;
  AsyncWebServerResponse *response = request->beginChunkedResponse(
      "text/csv",
      [history, pending = String(), stage = (uint8_t)0, count]
      (uint8_t *buffer, size_t maxLength, size_t) mutable -> size_t {
        size_t written = 0;
        while (written < maxLength) {
          if (pending.isEmpty()) {
            if (stage == 0) {
              pending = F("date,total_wh");
              for (uint8_t i = 0; i < count; ++i) {
                pending += F(",inverter_"); pending += String(i + 1);
                pending += F("_wh");
              }
              pending += '\n';
              stage = 1;
            } else if (stage == 1) {
              EnergyDayRecord record = {};
              if (history && history.read((uint8_t *)&record, sizeof(record)) == sizeof(record) &&
                  energyValidRecord(record)) {
                uint64_t total = 0;
                for (uint8_t i = 0; i < count; ++i) total += record.wh[i];
                pending = String(record.dateKey) + ',' +
                    String((uint32_t)(total > UINT32_MAX ? UINT32_MAX : total));
                for (uint8_t i = 0; i < count; ++i)
                  pending += ',' + String(record.wh[i]);
                pending += '\n';
              } else {
                if (history) history.close();
                stage = 2;
                continue;
              }
            } else if (stage == 2) {
              uint64_t total = 0;
              for (uint8_t i = 0; i < count; ++i) total += energyTodayWhFor(i);
              pending = String(energyDateKey) + ',' +
                  String((uint32_t)(total > UINT32_MAX ? UINT32_MAX : total));
              for (uint8_t i = 0; i < count; ++i)
                pending += ',' + String(energyTodayWhFor(i));
              pending += '\n';
              stage = 3;
            } else {
              return written;
            }
          }
          size_t available = min(maxLength - written, pending.length());
          memcpy(buffer + written, pending.c_str(), available);
          written += available;
          pending.remove(0, available);
        }
        return written;
      });
  response->addHeader("Content-Disposition", "attachment; filename=apsystems-energy-history.csv");
  request->send(response);
}

void energySendHistoryBackup(AsyncWebServerRequest *request) {
  AsyncWebServerResponse *response;
  if (SPIFFS.exists(ENERGY_HISTORY_FILE)) {
    response = request->beginResponse(SPIFFS, ENERGY_HISTORY_FILE,
                                      "application/octet-stream", false);
  } else {
    response = request->beginResponse(200, "application/octet-stream", "");
  }
  response->addHeader("Content-Disposition",
                      "attachment; filename=apsystems-energy-history.bin");
  response->addHeader("Cache-Control", "no-store");
  request->send(response);
}

void energyRestoreUploadBegin() {
  if (energyRestoreUploadFile) energyRestoreUploadFile.close();
  if (SPIFFS.exists(ENERGY_HISTORY_RESTORE_FILE))
    SPIFFS.remove(ENERGY_HISTORY_RESTORE_FILE);
  energyRestoreUploadStarted = true;
  energyRestoreUploadFailed = false;
  energyRestoreUploadError = String();
  energyRestoreUploadFile = SPIFFS.open(ENERGY_HISTORY_RESTORE_FILE, "w");
  if (!energyRestoreUploadFile) {
    energyRestoreUploadFailed = true;
    energyRestoreUploadError = F("Could not create the temporary restore file.");
  }
}

void energyRestoreUploadWrite(const uint8_t *data, size_t len, size_t totalAfterWrite) {
  if (!energyRestoreUploadStarted || energyRestoreUploadFailed || !len) return;
  if (totalAfterWrite > SPIFFS.totalBytes()) {
    energyRestoreUploadFailed = true;
    energyRestoreUploadError = F("The backup is larger than the history partition.");
    return;
  }
  if (!energyRestoreUploadFile || energyRestoreUploadFile.write(data, len) != len) {
    energyRestoreUploadFailed = true;
    energyRestoreUploadError = F("The restore upload could not be written. Check free storage.");
  }
}

void energyRestoreUploadClose() {
  if (energyRestoreUploadFile) energyRestoreUploadFile.close();
}

static bool energyValidateRestoreFile(String &error) {
  File candidate = SPIFFS.open(ENERGY_HISTORY_RESTORE_FILE, "r");
  if (!candidate) {
    error = F("The uploaded backup could not be opened.");
    return false;
  }
  if (candidate.size() % sizeof(EnergyDayRecord) != 0) {
    candidate.close();
    error = F("The backup is truncated or uses an incompatible record size.");
    return false;
  }
  EnergyDayRecord record = {};
  const size_t count = candidate.size() / sizeof(record);
  uint32_t last = 0;
  for (size_t index = 0; index < count; ++index) {
    if (candidate.read((uint8_t *)&record, sizeof(record)) != sizeof(record) ||
        !energyValidRecord(record) || record.dateKey <= last) {
      candidate.close();
      error = "Backup record " + String(index + 1) + F(" is unreadable, invalid or out of date order.");
      return false;
    }
    last = record.dateKey;
  }
  candidate.close();
  return true;
}

bool energyRestoreUploadFinish(String &message) {
  energyRestoreUploadClose();
  if (!energyRestoreUploadStarted) {
    message = F("No backup file was uploaded.");
    return false;
  }
  energyRestoreUploadStarted = false;
  if (energyRestoreUploadFailed) {
    message = energyRestoreUploadError;
    SPIFFS.remove(ENERGY_HISTORY_RESTORE_FILE);
    return false;
  }
  if (!energyValidateRestoreFile(message)) {
    SPIFFS.remove(ENERGY_HISTORY_RESTORE_FILE);
    return false;
  }

  if (!energyJournalReady) { message = "Recover existing history before replacing it."; return false; }
  if (SPIFFS.exists(ENERGY_HISTORY_PREVIOUS_FILE) && !SPIFFS.remove(ENERGY_HISTORY_PREVIOUS_FILE)) {
    message = "Cannot clear the previous restore file.";
    return false;
  }
  bool hadHistory = SPIFFS.exists(ENERGY_HISTORY_FILE);
  if (hadHistory && !SPIFFS.rename(ENERGY_HISTORY_FILE, ENERGY_HISTORY_PREVIOUS_FILE)) {
    message = F("Could not preserve the existing journal before restore.");
    SPIFFS.remove(ENERGY_HISTORY_RESTORE_FILE);
    return false;
  }
  if (!SPIFFS.rename(ENERGY_HISTORY_RESTORE_FILE, ENERGY_HISTORY_FILE)) {
    if (hadHistory && !SPIFFS.rename(ENERGY_HISTORY_PREVIOUS_FILE, ENERGY_HISTORY_FILE)) {
      energyJournalReady = false;
      message = F("Restore interrupted. Restart to recover the previous journal.");
      return false;
    }
    message = F("Could not activate the uploaded journal; the previous history was retained.");
    return false;
  }

  if (SPIFFS.exists(ENERGY_TODAY_CHECKPOINT_FILE) && !SPIFFS.remove(ENERGY_TODAY_CHECKPOINT_FILE)) {
    energyJournalReady = false;
    if (SPIFFS.rename(ENERGY_HISTORY_FILE, ENERGY_HISTORY_RESTORE_FILE))
      energyJournalReady = !hadHistory || SPIFFS.rename(ENERGY_HISTORY_PREVIOUS_FILE, ENERGY_HISTORY_FILE);
    message = "Could not remove today's checkpoint. Restore cancelled. Check storage before restarting.";
    return false;
  }
  energyHistoryBegin();
  if (!energyJournalReady || (SPIFFS.exists(ENERGY_HISTORY_PREVIOUS_FILE) &&
                              !SPIFFS.remove(ENERGY_HISTORY_PREVIOUS_FILE))) {
    message = "Journal activated but verification or cleanup failed. Retain your backup.";
    return false;
  }
  consoleOut(F("energy history: validated backup restored"));
  message = F("Production history restored. Current-day RAM counters were reset.");
  return true;
}

bool energyWipeHistory(String &message) {
  energyRestoreUploadClose();
  energyRestoreUploadStarted = false;
  energyRestoreUploadFailed = false;
  for (const char *path : {ENERGY_HISTORY_RESTORE_FILE, ENERGY_HISTORY_PREVIOUS_FILE,
                           "/energy-repair.tmp", "/energy-damaged.bin",
                           ENERGY_TODAY_CHECKPOINT_FILE, ENERGY_HISTORY_FILE}) {
    if (SPIFFS.exists(path) && !SPIFFS.remove(path)) {
      message = F("History wipe incomplete. Check storage and retry.");
      return false;
    }
  }
  energyHistoryBegin();
  consoleOut(F("energy history: permanently wiped by administrator"));
  message = F("Production history and current-day RAM counters were permanently wiped.");
  return true;
}
