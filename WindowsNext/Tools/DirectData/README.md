# MTB Native Data Engine

In Local AI, choose **Import data** and open a UTF-8 JSONL file. Review the entire batch, choose the studio or shared scope, then choose **Import all** or **Cancel**. A connected panel refreshes its references immediately. **Export data** lists direct IDs. Select one, review its contents and use **Save copy** with a new .jsonl filename. Both actions work offline without a model. Type search terms beside Find to rank local references. Clear the field and press Find to restore the list. No remote storage, credentials or sync are involved.

## Command line

WindowsNext builds mtb_direct_data with BUILD_TESTING enabled. For a separate build from the repository root, use

~~~sh
cmake -S WindowsNext/Tools/DirectData -B out/direct
cmake --build out/direct --config Release
ctest --test-dir out/direct -C Release --output-on-failure
~~~

The executable reads and writes the Local AI knowledge.mtbknowledge file. It does not require MCP, Python, a provider or a network. Close other writers and back up the AI folder before importing. Select the AI folder opened by the Local AI panel. For a first test use a disposable folder.

~~~sh
mtb_direct_data import demo-ai shared WindowsNext/Tools/DirectData/example.jsonl
mtb_direct_data search demo-ai game simulation
mtb_direct_data export demo-ai demo-tick-120 selected.jsonl
~~~

Review the batch and confirm with y. Reconnect Local AI to refresh its reference snapshot. Imported data is unverified with zero confidence and never becomes measured evidence. Hardware-filtered queries can omit it. Experiment history stays separate. Only entries created with the direct: prefix and import metadata are exported. Supply the original ID without that prefix. Choose the studio again when importing into another installation.

Use shared, game, asset3d, animation, movie or simulation. Follow example.jsonl exactly. Supported kinds are formula, algorithm, source-reference, benchmark, failure-lesson and design-decision. Use UTF-8 without BOM. Each batch holds at most 256 records or 4 MiB. Limits in UTF-8 bytes are 185 for ID, 512 for title, 2048 for source, 4096 each for summary and evidence, and 65536 combined for content, summary, evidence and four separators. One tag holds field lengths, leaving 63 user tags of 128 bytes each. Duplicate IDs across studios abort the batch. Recover damaged primary stores before importing. The OS releases the writer lock when the process exits. Its .mtb-native-writer file can remain. Older .direct-import.lock directories still block imports. Check for active writers before clearing a stale legacy lock.

## Offline storage

The checked 32 MiB knowledge.mtbknowledge snapshot and its backup remain authoritative for AI recall. A successful import still rewrites that compatibility snapshot. The separate mtb-native-v1.sqlite index commits changed direct records using a rollback journal. It updates on import and reconciles on search and export. Existing verified references and experiment history are excluded. No entries are promoted to verified knowledge.

Content is stored once per distinct byte sequence in the index. Metadata retains studio, source, tags and ID. The engine compares raw bytes, independent LZ4 blocks and Zstandard frames with raw or run-length blocks, and keeps the smallest encoding. The internal decoder only accepts this subset. FNV checksums detect accidental corruption. They do not authenticate data.

Reads try the session cache, then the indexed object, then the checked snapshot. The hot cache grows on reuse and shrinks on sustained misses between 256 KiB and 2 MiB of JSON. SQLite manages local disk pages with a 2 MiB cache target and a requested 16 MiB mapping window where supported. The original snapshot still loads into memory. Only selected indexed bodies are decoded on demand. The index adds disk usage and stores private reference material. Keep it in the local AI directory.

Find uses up to 16 normalized English terms, weights IDs and titles above body matches, indexes up to 512 distinct terms per reference and returns up to 100 IDs. The panel browses all studios. CLI searches include shared entries and the chosen studio. Model recall continues to use the existing studio-aware BM25 path.

MSVC links Windows system SQLite. Other desktop builds need an installed SQLite library. If the index is unavailable, ID export remains available from the knowledge file. To rebuild a damaged index, close all writers and move the index and any companion journal aside together. Reopen Export data. Preserve the knowledge file and its backup.
