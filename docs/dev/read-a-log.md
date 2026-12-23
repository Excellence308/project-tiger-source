# Read a log without sharing it

Run `./tiger.ps1 log <file>` on one local UTF-8 or BOM-marked UTF-16 text log. The command prints only a line count and the number of lines containing error, warning, fatal, panic or timeout markers. A line can belong to more than one category. No filenames, messages, times, player IDs or raw excerpts are included. Inputs over 64 MiB or with a line over one million characters are refused.

Counts are a starting point, not a diagnosis. Check the first relevant line and its preceding action privately; even a line saying "no error" matches the word. Share a description of the failed step, not a raw tester log.
