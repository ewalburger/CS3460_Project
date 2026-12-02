# Milestone 3 - System Design for Refactoring

During Milestone 4 we were successfully able to implement the design that we proposed during Milestone 3.
We did not need to update the class design, interfaces, or diagrams, because our implementation did not need to be changed from the original design.
You can find an "Evaluation Results" section at the bottom of the document.
All of the tests that we implemented passed, and our manual testing confirmed that the system still works as expected after refactoring.
We added a new table to the Test Design section of the document explaining what tests we created and how they satisfy the original testing cases.
We also successfully implemented the design pattern that we proposed as an optional bonus for Milestone 3.

## 1. Requirements Analysis

This system captures live network flow for TCP and UDP packets. The program prints off live flow reports in a specified interval. Flow is sorted by the number of packets or number of bytes specified by the user. The system uses threads to maintain persistent flow records and print packet reports as packets arrive.

| ID | Requirement |
| :------ | :------- |
| R1 | capture flow packets as they become available |
| R2 | allow the user to select and open an interface |
| R3 | report TCP or UDP depending on the packet |
| R4 | interrupting the program stops the program clearly without abnormal termination |
| R5 | user selects interval, the program then reports every interval |
| R6 | each report shows one row per directional 5 tuple (flow) along with the number of packets per 5 tuple | 
| R7 | user selects byte sort mode or packet sort mode and sorts in descending order by # of packets or # of bytes |
| R8 | byte statistics and packet reporting are persistent accross reports (updates instead of new) |
| R9 | user selects number of displayed flow rows |

## 2. System Design

### Major Classes
Our existing program is already partially object-oriented: PacketQueue, FlowAggregator, and Reporter are classes, while PacketInfo, FlowKey, and FlowStats are data structures.
The main opportunity for this redesign is to move responsibilities currently spread across free functions and main.cpp into cohesive classes.
Below is a table with each class that we plan on making for the final milestone, along with the class's main responsibility and the requirements it satisfies.
By splitting our code up into smaller classes, we are making our design more modular, which will improve readability and maintainability.

| Class	 | Responsibility	| Existing code to move | Requirements Satisfied |
| :------ | :-------: | :------: | :------: |
| NetworkInterfaceManager	| Discover interfaces, display them, validate the user’s selection	| get_and_display_interfaces() | R2 | 
| PcapCapture	| Own the pcap_t handle and capture packets |	open_pcap_handle(), capture_loop() | R1, R3 |
| PacketParser | Convert raw Ethernet/IP/TCP/UDP bytes into PacketInfo |	parse_headers() | R3 (this gathers info used in later requirements) |
| Packet |	Represent a parsed packet with addresses, ports, protocol, and size	| Replace or wrap PacketInfo | formats info for later requirements |
| FlowRow |	Represent one communication flow and update its statistics | Combine FlowKey and FlowStats | R6, R8 | 
| FlowAggregator	| Store flows, update them, and produce snapshots |	Keep existing FlowAggregator | R6, R8 |
| ReportConfiguration	| Store interval, number of flows, and sorting choice	| Input variables in main() | R5, R6, R7, R9 |
| SortStrategy | Define the interface for sorting flow snapshots | New interface | R7 | | PacketCountSortStrategy | Sort flows by packet count in descending order | New class implementing SortStrategy | R7 | | ByteCountSortStrategy | Sort flows by byte count in descending order | New class implementing SortStrategy | R7 |
| ReportFormatter	| Sort and format flow data for display	| Keep existing Reporter | R3, R5, R6, R7, R9 |
| FlowMonitor	| Coordinate capture, queue processing, aggregation, and reporting threads | Most of main.cpp | R4, covers all requirements |

- The `NetworkInterfaceManager` manages the network interfaces on the computer. It finds available interfaces using `pcap_finalldevs()`, and stores the interface names and descriptions. This class also displays the interfaces to the user to be selected, and validates the selected interface number. Finally, it returns the selected interface name. All of these actions satisfy R2.

- The `PcapCapture` is used to capture the packets. It gets the raw data in the capture loop from the pcap handle before passing it to the PacketParser for processing. This allows us to capture packets as they arrive, which is required to report TCP and UDP packets, helping to satisfy R1 and R3.

- The `PacketParser` takes the raw data of a captured packet and converts it into a Packet. It is responsible for making the information of the raw packet intelligible for later report. Since it is used to make reporting TCP and UDP packets easier, it helps satisfy R3.

- The `Packet` is the representation of a packet used to make reporting easier. It is used to update FlowRows in the FlowAggregator. Its formatting helps make several requirements later on simpler.
   
- The `FlowRow` represents a communication flow. It is stored in the FlowAggregator and gets updated if a Packet comes in from the same line of communication. Since each FlowRow is separate based on the line of communication, and it is stored and updated, they help to satisfy R6 and R8.

- The `FlowAggregator` stores the `FlowRows`, updates them, and produces snapshots. By storing and updating the FlowRows, it helps to satisfy R6 and R8.

- `ReportConfiguration` stores and validates the user's reporting choices in one object. These choices include the reporting interval, maximum number of rows to display, and sort criterion.

- `SortStrategy` defines a common interface for ordering a flow snapshot. This lets the report use different sorting rules without placing those rules directly in ReportFormatter.

- `PacketCountSortStrategy` implements SortStrategy by ordering flows by packet count in descending order. It is selected when the user chooses packet sort mode.

- `ByteCountSortStrategy` implements SortStrategy by ordering flows by byte count in descending order. It is selected when the user chooses byte sort mode.

- `ReportFormatter` converts flow data into text that is readable by the user. It uses the selected SortStrategy to order the snapshot, applies the configured row limit, and formats the result. The current Reporter class performs much of this responsibility, so ReportFormatter could be an updated version of it.

- `FlowMonitor` is the main application coordinator. It connects the capture, queue, aggregation, and reporting classes. Most of the logic it will contain is currently inside main.cpp. This logic includes creating the packet queue, starting the capture thread, starting the reporting thread, stopping threads, joining threads, and handling capture errors. This class is responsible for queue behavior and updating the flow aggregator. It also handles the clean termination, closes the queue and all the worker threads when the program is finished. It uses the sort criterion in ReportConfiguration to select the appropriate sorting strategy before requesting a report.

### UML diagram and Class Relationships

```mermaid
classDiagram
    class NetworkInterfaceManager {
        +discoverInterfaces() vector~string~
        +displayInterfaces()
        +selectInterface() string
    }

    class PcapCapture {
        -PcapHandle handle
        -PacketParser parser
        +open(interfaceName)
        +capturePackets(queue)
        +stop()
    }

    class PacketParser {
        +parse(bytes, caplen, wireBytes) optional~Packet~
    }

    class Packet {
        +sourceIp string
        +destinationIp string
        +sourcePort uint16
        +destinationPort uint16
        +protocol TransportProtocol
        +wireBytes uint32
    }

    class PacketQueue {
        +push(packet)
        +pop() optional~Packet~
        +close()
    }

    class FlowRow {
        +FlowKey key
        +FlowStats stats
        +recordPacket(bytes)
    }

    class FlowAggregator {
        -flows map
        +update(packet)
        +snapshot() FlowSnapshot
    }

    class ReportConfiguration {
        +interval int
        +numberToShow int
        +sortCriterion SortCriterion
    }

    class SortStrategy {
        <<interface>>
        +sort(snapshot) FlowSnapshot
    }

    class PacketCountSortStrategy {
        +sort(snapshot) FlowSnapshot
    }

    class ByteCountSortStrategy {
        +sort(snapshot) FlowSnapshot
    }

    class ReportFormatter {
        +format(snapshot, configuration, strategy) string
    }

    class FlowMonitor {
        -PcapCapture capture
        -PacketQueue packetQueue
        -FlowAggregator aggregator
        -ReportFormatter formatter
        -ReportConfiguration configuration
        +run()
        -selectSortStrategy() SortStrategy
        -capturePackets()
        -aggregatePackets()
        -reportFlows()
    }

    NetworkInterfaceManager ..> PcapCapture : selects interface
    PcapCapture *-- PacketParser : owns
    PcapCapture --> PacketQueue : pushes packets
    PacketParser ..> Packet : creates
    PacketQueue o-- Packet : stores
    FlowMonitor *-- PcapCapture
    FlowMonitor *-- PacketQueue
    FlowMonitor *-- FlowAggregator
    FlowMonitor *-- ReportFormatter
    FlowMonitor *-- ReportConfiguration
    FlowAggregator *-- FlowRow : stores
    FlowAggregator ..> Packet : processes
    ReportFormatter ..> FlowRow : formats
    ReportFormatter ..> ReportConfiguration : uses
    ReportFormatter ..> SortStrategy : uses
    PacketCountSortStrategy ..|> SortStrategy
    ByteCountSortStrategy ..|> SortStrategy
```

### Class Interactions
The classes will work together as a pipeline coordinated by `FlowMonitor`
1.  `NetworkInterfaceManager -> PcapCapture` 
    - `NetworkInterfaceManager` discovers avaiable interfaces and lets a user choose one. The selected interface name is passed to `PcapCapture`, which opens it through `libcap`.
2. `PcapCapture -> PacketParser`
   - `PcapCapture` receives raw packets from the network. It passes their raw bytes to `PacketParser`, which extracts IP addresses, ports, protocol, and packet size.
3. `PacketParser -> Packet`
   - If the packet is valid, `PacketParser` creates a `Packet` object. Invalid or unsupported packets are ignored.
4. `PcapCapture -> PacketQueue`
   - Parsed packets are pushed into the thread-safe `PacketQueue`. This allows packet capture to continue while another thread processes packets.
5. `PacketQueue -> FlowMonitor`
   - `FlowMonitor` runs a processing thread that removes packets from the queue. It passes each packet to `FlowAggregator`.
6. `Packet -> FlowAggregator`
   - `FlowAggregator` uses the packet’s five-tuple—protocol, source IP, source port, destination IP, and destination port—to identify its flow.
7. `FlowAggregator -> FlowRow`
   - For a new five-tuple, the aggregator creates a FlowRow. For an existing flow, it updates that row’s packet count and byte count. The flow data persists across reports.
8. `ReportConfiguration -> FlowMonitor`
   - `ReportConfiguration` stores the user's interval, sort criterion, and maximum number of rows. `FlowMonitor` uses the interval to determine when reports should be generated.
9. `FlowMonitor -> SortStrategy`
   - When generating a report, `FlowMonitor` selects `PacketCountSortStrategy` or `ByteCountSortStrategy` based on the configured sort criterion.
10. `FlowAggregator -> ReportFormatter`
   - At each reporting interval, `FlowMonitor` requests a snapshot of the flow table from `FlowAggregator` and passes it to `ReportFormatter`.
11. `ReportFormatter -> SortStrategy`
   - `ReportFormatter` uses the selected strategy to sort the snapshot, then applies the configured row limit.
12. `ReportFormatter -> User`
   - The formatter converts the selected flow rows into readable text showing TCP or UDP, addresses, ports, packet counts, and byte counts.
13. Shutdown Interactions
    - When the user presses `Ctrl+C`, `FlowMonitor` signals `PcapCapture` to stop. The queue is closed, worker threads finish processing, and all threads are joined before the program exits normally.

## 3. Test Design

Tests are organized around the nine planned scenarios below. They use controlled packet data and a fake capture source where capture behavior needs to be tested without depending on a live network. The cases include both normal behavior and selected edge cases, such as reverse-direction flows, invalid interface selections, empty snapshots, and shutdown.

|Test ID| Requirement ID | Test Setup | Classes involved | Expected result |
|------|---|---|---|---|
| T1 | R1 | Provide several packets through a fake capture source and verify they are processed as they become available. | `PcapCapture`, `PacketParser`, `PacketQueue`, `FlowMonitor` | Each available packet is parsed, queued, and aggregated without waiting for the capture to end. |
| T2 | R2 | Supply a list of interfaces, select a valid interface, and attempt to open it. Also test invalid selections. | `NetworkInterfaceManager`, `PcapCapture` | A valid interface opens successfully; invalid choices produce a clear error without crashing. |
| T3 | R3 | Create one TCP packet and one UDP packet with the same addresses and ports. | `PacketParser`, `Packet`, `FlowAggregator`, `ReportFormatter` | The packets are classified correctly and appear as separate TCP and UDP flows. |
| T4 | R4 | Trigger the stop mechanism, simulating `SIGINT`, while capture and reporting threads are running. | `PcapCapture`, `FlowMonitor`, `PacketQueue` | Capture stops, the queue closes, worker threads join, and the program exits normally with a clear message. |
| T5 | R5 | Configure a one-second reporting interval and measure report timestamps. | `ReportConfiguration`, `FlowMonitor`, `ReportFormatter` | Reports are produced approximately once per configured interval. |
| T6 | R6 | Send packets for two directional flows: A → B and B → A. | `Packet`, `FlowRow`, `FlowAggregator` | Two rows are produced because reversed source/destination fields represent different flows. |
| T7 | R7 | Add flows with known packet and byte totals, then test both sorting strategies. | FlowAggregator, ReportFormatter, PacketCountSortStrategy, ByteCountSortStrategy | PacketCountSortStrategy sorts by packet count descending, and ByteCountSortStrategy sorts by byte count descending. |
| T8 | R8 | Add packets, take a snapshot, add more packets, and take another snapshot. | `FlowAggregator`, `FlowRow` | Existing flow totals increase rather than being reset or duplicated. |
| T9 | R9 | Configure the report to show 1, 3, or more rows. | `ReportConfiguration`, `ReportFormatter` | The report contains no more than the requested number of rows. |

### Implemented GoogleTest Cases

The nine design IDs are scenarios; they are covered by 15 individual GoogleTest cases. The table below lists each implemented case, its design mapping, what it verifies, and the result.

| GoogleTest case | Design ID(s) | Test case coverage | Result |
|---|---|---|---|
| `PacketParserTest.ParsesTcpPacketFields` | T3 | Parses TCP source/destination addresses and ports, protocol, and wire-byte count. | Pass |
| `PacketParserTest.ParsesUdpPacketFields` | T3 | Parses UDP protocol, ports, and wire-byte count. | Pass |
| `PacketParserTest.RejectsTruncatedAndUnsupportedPackets` | T3 | Rejects truncated Ethernet/transport data, unsupported protocols, and later IP fragments. | Pass |
| `FlowAggregatorTest.KeepsReverseDirectionsAsSeparateFlows` | T6 | Aggregates A→B and B→A into two directional flow rows. | Pass |
| `FlowAggregatorTest.SeparatesProtocolsAndAccumulatesAcrossSnapshots` | T3, T8 | Keeps TCP and UDP with the same endpoints separate; verifies packet and byte totals persist and increase across snapshots. | Pass |
| `SortStrategyTest.SortsByPacketsAndBytesDescendingWithoutChangingInput` | T7 | Verifies both strategies sort descending and do not mutate the input snapshot. | Pass |
| `ReportFormatterTest.AppliesRowLimitAndFormatsProtocolAndStatistics` | T3, T7, T9 | Verifies report fields, packet-based ordering, and limits of 1, 2, and 3 rows. | Pass |
| `ReportFormatterTest.FormatsEmptySnapshotAndAllowsZeroRows` | T9 | Verifies empty-flow output and a zero-row display limit. | Pass |
| `ReportConfigurationTest.RejectsInvalidIntervalAndNegativeRowLimit` | T5, T9 | Rejects out-of-range intervals and a negative row limit. This checks configuration validation, not report timing. | Pass |
| `PacketQueueTest.PopsPacketsInOrderAndDrainsAfterClose` | T1, T4 | Verifies FIFO packet delivery and draining queued packets after close. | Pass |
| `PacketQueueTest.CloseUnblocksWaitingConsumerAndRejectsLaterPushes` | T1, T4 | Verifies close wakes a blocked consumer and that later pushes are ignored. | Pass |
| `NetworkInterfaceManagerTest.ValidSelectionOpensAndInvalidSelectionsFail` | T2 | Supplies a test interface list, passes a valid selection to a fake capture source's `open`, and checks invalid selections report an error. | Pass |
| `FlowMonitorTest.AggregatesPacketsBeforeCaptureCompletes` | T1 | Parses several frames through the fake source and verifies the monitor reports their aggregate before capture is released. | Pass |
| `FlowMonitorTest.StopsCaptureAndJoinsWorkersAfterSigint` | T4 | Raises `SIGINT` during fake capture and verifies capture is stopped and `run()` returns without an exception. | Pass |
| `FlowMonitorTest.ReportsAtConfiguredIntervals` | T5 | Records report timestamps and verifies successive one-second interval reports are approximately one second apart. | Pass |

The interface test exercises selection and the monitor's call to the injected fake source; it does not open a real libpcap interface. Likewise, the shutdown test verifies the monitor/capture-source coordination with a fake source rather than testing live packet capture.

## Optional Bonus - Strategy Design Pattern

The Strategy design pattern fits our design well, especially for flow sorting.
Without the Strategy Design Pattern, the ReportFormatter has separate packet and byte sorting responsibilities and the ReportConfiguration stores which mode the user chooses.
But with the Strategy design pattern, we can make the sorting rules interchangeable without tying them to the ReportFormatter.
This will help with class specificity and modularity.
Applying this model is helpful for making each sort rule independently testable and separate from the text formatting done in the ReportFormatter.
Our plan is to introduce a sorting interface with two implementations:

* `PacketCountSortStrategy` which sorts by packet count, descending
* `ByteCountSortStrategy` which sorts by byte count, descending

## Evaluation Results

Through writing tests we found that our code continues to work as expected after refactoring it to be object oriented.
All 15 GoogleTest cases passed in three consecutive runs (45 successful test executions total).
Together they cover all nine planned scenarios using controlled inputs and a fake capture source.
A remaining limitation is that the suite does not capture live traffic or validate live libpcap interface discovery/open behavior.
For a CI/CD pipeline, the live capture path could be tested separately in a controlled virtual network environment.
