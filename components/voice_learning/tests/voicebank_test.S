/* Match ESP-IDF's linker symbol names with the real checked-in audio bank. */
.section .rdata,"dr"
.balign 4
.globl _binary_voicebank_bin_start
.globl _binary_voicebank_bin_end
_binary_voicebank_bin_start:
.incbin "assets/voicebank.bin"
_binary_voicebank_bin_end:

.balign 4
.globl _binary_prefix_ima_bin_start
.globl _binary_prefix_ima_bin_end
_binary_prefix_ima_bin_start:
.incbin "assets/prefix_ima.bin"
_binary_prefix_ima_bin_end:
