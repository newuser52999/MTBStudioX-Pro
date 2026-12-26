# MTB Native Data Engine

In Local AI, choose **Import data** and open a UTF-8 JSONL file. Use Previous and Next to review eight items (headers or content blocks) per page, choose the studio or shared scope, then choose **Import all** or **Cancel**. A connected panel refreshes its references immediately. **Export data** lists direct IDs. Select one, review its contents and use **Save copy** with a new .jsonl filename. Both actions work offline without a model. Type search terms beside Find to rank local references. Clear the field and press Find to restart at the first page. No remote storage, credentials or sync are involved.

## Command line

WindowsNext builds mtb_direct_data with BUILD_TESTING enabled. For a separate build from the repository root, use

~~~sh
cmake -S WindowsNext/Tools/DirectData -B out/direct
cmake --build out/direct --config Release
ctest --test-dir out/direct -C Release --output-on-failure
~~~

The executable and Local AI share mtb-knowledge-v2.sqlite. It does not require MCP, Python, a provider or a network. Close other writers and back up the AI folder before importing. Select the AI folder opened by the Local AI panel. For a first test use a disposable folder.

~~~sh
mtb_direct_data import demo-ai shared WindowsNext/Tools/DirectData/example.jsonl
mtb_direct_data search demo-ai game simulation
mtb_direct_data export demo-ai demo-tick-120 selected.jsonl
~~~

Review the batch and confirm with y. Reconnect Local AI to refresh its reference snapshot. Imported data is unverified with zero confidence and never becomes measured evidence. Hardware-filtered queries can omit it. Experiment history stays separate. Only entries created with the direct: prefix and import metadata are exported. Supply the original ID without that prefix. Choose the studio again when importing into another installation.

Use shared, game, asset3d, animation, movie or simulation. Follow example.jsonl exactly. Supported kinds are formula, algorithm, source-reference, benchmark, failure-lesson and design-decision. Use UTF-8 without BOM. There is no fixed file, line, content size or record count limit. Metadata limits in UTF-8 bytes are 185 for ID, 512 for title, 2048 for source and 4096 each for summary and evidence. One tag holds field lengths, leaving 63 user tags of 128 bytes each. Duplicate IDs across studios abort the batch. Recover damaged primary stores before importing. The OS releases the writer lock when the process exits. Its .mtb-native-writer file can remain. Older .direct-import.lock directories still block imports. Check for active writers before clearing a stale legacy lock.

## Incremental knowledge storage

The first approved import migrates the existing checked knowledge.mtbknowledge snapshot into a staging database. The original snapshot, its .bak file, the v1 cache and learning.mtblearn are left alone. The migration retains IDs, studio, tags, source, timestamps, verification and confidence. If the legacy primary is unreadable, imports stop until it is recovered. Opening a legacy collection for export uses a temporary in-memory database.

After a successful migration, **mtb-knowledge-v2.sqlite is the authoritative store**. Do not delete it to rebuild an index. Back up the entire AI directory with the application and writers closed. The old snapshot does not contain subsequent imports. Keep old versions from writing into the same directory.

Each approved batch appends its objects, references, postings and count in one transaction. An ID conflict rejects the entire batch. No 32 MiB or 8,192-entry aggregate limit applies to this database. Disk space, SQLite limits and per-record validation still apply.

Large content is split on UTF-8 boundaries around 24–32 KiB. Each reference keeps one ID. Review pages display its header followed by numbered blocks. Search indexes all blocks, including words spanning boundaries. Local AI selects a UTF-8 excerpt of up to 768 bytes per reference within the retrieved text. It favours nearby distinct search terms and shows the opening passage when only metadata matches. The export selector shows a marked preview and Save copy streams the whole reference. Use this version or newer for block records. Existing single-object references remain readable without conversion.

The panel and CLI stream the file into a private temporary SQLite database with a 1 MiB page cache target. Leave space for the staged JSONL, ID index, destination growth and rollback journal. Closing the review releases the temporary database. The original file is never reread after approval. The panel validates and saves on background workers. Cancel before the transaction commits to abort. An invalid record, duplicate ID, read failure or write failure aborts the entire import. The CLI prints the preview incrementally before prompting for confirmation. The episodic learning file uses its original format and limits.

The database stores each distinct knowledge body once plus a recovery copy per object. This can recover an individual damaged payload, not a destroyed database. Checksums detect accidental damage. SQLite provides rollback journaling. The RAM cache adapts within a 256 KiB to 2 MiB target and SQLite requests a 16 MiB mapping window. Only selected records are decoded.

The panel shows 100 IDs at a time. Next continues from the last ID. Clear the search box and press Find to restart. Find searches across pages and returns up to 100 ranked matches. Local AI applies studio and verification filters and reranks a bounded candidate set using BM25. MSVC links Windows SQLite. Other desktop builds need a local SQLite library.

## Optional local answer check

With an existing offline model server, run `ai_direct_data_test --live-quality http://127.0.0.1:18830 MODEL_ID` using its loopback port and exact advertised ID. Windows uses WinHTTP. Linux requires a local libcurl development installation and the CMake option `-DMTB_QUALITY_CURL=ON`. Nothing starts or fetches a model. Use a local-only server with remote forwarding disabled.

This opt-in test imports one synthetic 1.32 MB atlas into a temporary store and reopens it. Four questions require exact values from the beginning, a block boundary, the middle and a later passage sharing common words with the first block. Two require UNKNOWN for missing or out-of-scope facts. The test rejects fallback answers and checks what evidence reached the provider. It measures exact lookup and abstention on this fixture. Standard CI tests retrieval and prompt construction without requiring weights.

Named lookup prompts beginning with For, About or Regarding followed by a short capitalized ASCII topic and a comma require that topic in the reference title, ID or selected passage. This conservative filter can omit aliases. When the selected passage contains a single distinct identifier with letters, digits and a hyphen or underscore, the prompt also quotes it as a separate field. Stored data and raw model output stay unchanged.
