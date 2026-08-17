# Embedded Testing & Verification Matrix

| Test ID | Test Scenario | Stimulus / Sensor Input | Expected Hardware Response | Result |
| :--- | :--- | :--- | :--- | :--- |
| **TC-01** | All Bays Clear | All 4 HC-SR04 distances > 60 cm | OLED: `4 / 4 Free`, All Green LEDs ON, Gate opens | **PASS** |
| **TC-02** | Single Bay Occupied | Sensor 1 distance set to 15 cm | Bay 1 Red LED ON, Count = 3 on OLED/Web | **PASS** |
| **TC-03** | Multiple Bays Filled| Sensors 1, 2, 3 < 30 cm | Bays 1,2,3 Red LEDs ON, Bay 4 Green ON, Count = 1 | **PASS** |
| **TC-04** | Total Lot Saturation| All 4 sensors < 20 cm | OLED: `LOT FULL!`, Buzzer Beeps, Barrier Locked | **PASS** |
| **TC-05** | Bay De-allocation | Sensor 1 distance set back to 75 cm | Bay 1 Green LED ON, Count = 1, Buzzer turns OFF | **PASS** |
| **TC-06** | Sensor Signal Glitch| 1-cycle spurious 5 cm pulse | Debounce rejects spike; state remains unchanged | **PASS** |
| **TC-07** | Sensor Disconnect | Sensor Echo line floating / timed out | Fallback clamps distance to 400 cm (Safe State) | **PASS** |