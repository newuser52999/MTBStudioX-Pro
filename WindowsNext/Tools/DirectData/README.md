# Local AI reference exchange

In Local AI, choose **Import data** and open a UTF-8 JSONL file. Review the entire batch, choose the studio or shared scope, then choose **Import all** or **Cancel**. A connected panel refreshes its references immediately. **Export data** lists direct IDs. Select one, review its contents and use **Save copy** with a new .jsonl filename. Both actions work offline without a model. The panel never syncs to Cloudflare. Keep optional R2 transfers separate and avoid concurrent writers.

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
mtb_direct_data export demo-ai demo-tick-120 selected.jsonl
~~~

Review the batch and confirm with y. Reconnect Local AI to refresh its reference snapshot. Imported data is unverified with zero confidence and never becomes measured evidence. Hardware-filtered queries can omit it. Experiment history stays separate. Only entries created with the direct: prefix and import metadata are exported. Supply the original ID without that prefix. Choose the studio again when importing into another installation.

Use shared, game, asset3d, animation, movie or simulation. Follow example.jsonl exactly. Supported kinds are formula, algorithm, source-reference, benchmark, failure-lesson and design-decision. Use UTF-8 without BOM. Each batch holds at most 256 records or 4 MiB. Limits in UTF-8 bytes are 185 for ID, 512 for title, 2048 for source, 4096 each for summary and evidence, and 65536 combined for content, summary, evidence and four separators. One tag holds field lengths, leaving 63 user tags of 128 bytes each. Duplicate IDs across studios abort the batch. Recover damaged primary stores before importing. If interrupted, check for active writers before removing a stale .direct-import.lock directory.

## Optional object transfer

The separate Python 3.9+ helper is never invoked by the executable. Supply a private, short-lived R2 object URL in MTB_R2_PUT or MTB_R2_GET. Review a selected file before sharing. Push can overwrite the remote object. Pull creates a new file for separate review and import. No automatic sync.

~~~sh
python optional_r2.py push selected.jsonl
python optional_r2.py pull downloaded.jsonl
python -B test_r2.py
~~~

CTest runs the offline R2 tests when Python 3.9+ is available. They use synthetic data and a loopback HTTP server, including a truncated response. The native Windows panel test opens real Open and Save As dialogs in its own test window using disposable files. It checks cancellation and Unicode filenames. No credentials are needed for these tests.
