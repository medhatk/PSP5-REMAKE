/* psp5 authentic – import of sceMpegGetAvcNalAu of the library sceMpeg (NID 0x11F95CF1, the same in PPSSPP's list of the library). The PSPSDK's stubs do not have it: it takes a sample of an MP4
 * (the NAL units with their lengths in front, as the file has them) and the parameter sets, and makes the access unit that sceMpegAvcDecode wants; see hwavc.h.
 *
 * Emits a pspimport-format entry (user-mode weak import 0x00090000, matching libpspmpeg) under its own stub symbol so it survives -Wl,--gc-sections regardless of link order and is fixed up by psp-fixup-imports. */
	.set noreorder

	.section .rodata.sceResident, "a"
	.word   0
__stub_modulestr_sceMpegVsh:
	.asciz  "sceMpeg"
	.align  2

	.section .lib.stub, "a", @progbits
	.globl  __stub_module_sceMpegVsh
__stub_module_sceMpegVsh:
	.word   __stub_modulestr_sceMpegVsh
	.word   0x00090000
	.word   0x5
	.word   __executable_start
	.word   __executable_start

	.section .sceStub.text, "ax", @progbits
	.globl  sceMpegGetAvcNalAu
	.type   sceMpegGetAvcNalAu, @function
	.ent    sceMpegGetAvcNalAu, 0
sceMpegGetAvcNalAu:
	.word   __stub_module_sceMpegVsh
	.word   0x11F95CF1
	.end    sceMpegGetAvcNalAu
	.size   sceMpegGetAvcNalAu, .-sceMpegGetAvcNalAu

	.section .rodata.sceNid, "a"
	.word   0x11F95CF1
