#include "build/stdafx.h"
#include "ShellcodeBuilder.h"
namespace Shellcode {
ShellcodeBuilder::ShellcodeBuilder(Arch arch) {

}
ShellcodeBuilder::~ShellcodeBuilder() {

}
void ShellcodeBuilder::Reset() const {
}
UINT ShellcodeBuilder::Size() const {
	return 0;
}
bool ShellcodeBuilder::IsBuilt() const {
	return false;
}

VariableHandle ShellcodeBuilder::AddVariable(const std::string& name, uint64_t init, Storage) {
	return VariableHandle();
}
void ShellcodeBuilder::RemoveVariable(const std::string& name) {
}

void ShellcodeBuilder::SetVariable(const std::string& name, uint64_t value) {
}

VariableHandle ShellcodeBuilder::GetVariable(const std::string& name) const {
	return VariableHandle();
}
bool ShellcodeBuilder::HasVariable(const std::string& name) const {
	return false;
}
void ShellcodeBuilder::CallFunction(uint64_t fn_addr, CallConv cc, std::span<const Arg> args) {
}
x86::Gp ShellcodeBuilder::CallFunctionRet(uint64_t fn_addr, CallConv cc, std::span<const Arg> args, ReturnType ret) {
	return x86::Gp();
}
void ShellcodeBuilder::InvokeIndirect(x86::Mem fn_ptr, CallConv cc, std::span<const Arg> args) {
}
void ShellcodeBuilder::EmitCallThunk(uint64_t fn_addr) {
}
void ShellcodeBuilder::EmitMov(x86::Gp dst, uint64_t imm) {
	guard("mov r, imm");
	asm_.mov(dst, imm);   // Asmjit 自动选编码
}
void ShellcodeBuilder::EmitMov(x86::Gp dst, x86::Gp src) {
	guard("mov r, r");
	if (dst.size() != src.size())
		throw std::invalid_argument("EmitMov: register size mismatch");
	asm_.mov(dst, src);
}
void ShellcodeBuilder::EmitMov(x86::Mem dst, x86::Gp src) {
	guard("mov [mem], r");
	if (dst.has_size() && dst.size() != src.size())
		throw std::invalid_argument("EmitMov: mem/reg size mismatch");
	asm_.mov(dst, src);
}
void ShellcodeBuilder::EmitLea(x86::Gp dst, x86::Mem src) {
	guard("lea");
	if (dst.size() != 8 && dst.size() != 4)
		throw std::invalid_argument("EmitLea: dst must be 32/64-bit Gp");
	asm_.lea(dst, src);
}
DEFINE_BINOP(Xor, xor_)
DEFINE_BINOP(Add, add)
DEFINE_BINOP(Sub, sub)
DEFINE_BINOP(And, and_)
DEFINE_BINOP(Or, or_)
void ShellcodeBuilder::EmitPush(x86::Gp r) {
	guard("push");
	if (r.size() != 8)   // push r32 在 x64 下非法（push 只压 64 位或 16 位）
		throw std::invalid_argument("EmitPush: only 64-bit Gp allowed");
	if (r == x86::rsp)
		throw std::invalid_argument("EmitPush: push rsp has undefined semantics");
	asm_.push(r);
	++manual_push_count_;   // 若实现了"已压栈计数"，这里要跟踪
}
void ShellcodeBuilder::EmitPop(x86::Gp r) {
	guard("pop");
	if (r.size() != 8)
		throw std::invalid_argument("EmitPop: only 64-bit Gp allowed");
	asm_.pop(r);
	--manual_push_count_;
}
void ShellcodeBuilder::EmitNop() {
	guard("nop");
	asm_.nop();
}
void ShellcodeBuilder::EmitInt3() {
	guard("int3");
	asm_.int3();
}
void ShellcodeBuilder::EmitRet() {
	guard("ret");
	if (auto_epilogue_)
		throw std::logic_error("EmitRet: auto_epilogue_ is on; "
							   "either disable it or don't emit ret manually");
	asm_.ret();
}
void ShellcodeBuilder::EmitCmp(x86::Gp a, x86::Gp b) {
	guard("cmp r, r");
	if (a.size() != b.size()) throw std::invalid_argument("EmitCmp: size mismatch");
	emit_flags_guard_begin();   // cmp 改 flags
	asm_.cmp(a, b);
	emit_flags_guard_end();
}
void ShellcodeBuilder::EmitCmp(x86::Gp a, uint64_t imm) {
	guard("cmp r, imm");
	emit_flags_guard_begin();
	asm_.cmp(a, imm);
	emit_flags_guard_end();
}
// 当前进度
LabelHandle ShellcodeBuilder::NewLabel() {
	if (built_)
		throw std::logic_error("NewLabel: already built");
	uint32_t id = next_label_id_++;
	labels_.emplace(id, asm_.new_label());   // Asmjit 分配一个未绑定的 Label
	if (verbose_)
		std::fprintf(stderr, "[label] new id=%u\n", id);
	return LabelHandle{ id, true };
}
void ShellcodeBuilder::BindLabel(LabelHandle h) {
	if (built_)
		throw std::logic_error("BindLabel: already built");
	if (!h.valid)
		throw std::invalid_argument("BindLabel: invalid handle");

	auto it = labels_.find(h.id);
	if (it == labels_.end())
		throw std::invalid_argument("BindLabel: unknown label id (stale handle?)");

	// 同一标签只能绑定一次
	if (code_.is_label_bound(h.id))
		throw std::logic_error("BindLabel: label already bound");

	asm_.bind(it->second);   // 把标签绑定到"当前发射位置"

	if (verbose_)
		std::fprintf(stderr, "[label] bind id=%u at code offset %zu\n",
					 h.id, code_.code_size());
}
void ShellcodeBuilder::Jmp(LabelHandle h) {
	guard("jmp");
	if (!h.valid) throw std::invalid_argument("Jmp: invalid handle");
	auto it = labels_.find(h.id);
	//if (it == labels_.end() || it->second.gen != h.generation)
	//	throw std::invalid_argument("Jmp: stale/unknown handle");
	asm_.jmp(it->second);
}
void ShellcodeBuilder::Jcc(x86::CondCode, LabelHandle) {
}
RelocId ShellcodeBuilder::RegisterExternal(std::string name, uint64_t addr) {
	return RelocId();
}
void ShellcodeBuilder::PatchExternal(RelocId, uint64_t new_addr) {
}
void ShellcodeBuilder::Relocate(uint64_t base) {
}
void ShellcodeBuilder::SetAutoPrologue(bool) {
}
void ShellcodeBuilder::SetAutoEpilogue(bool) {
}
void ShellcodeBuilder::ProtectRegisters(std::span<const x86::Gp>) {
}
void ShellcodeBuilder::PreserveFlags(bool) {
}
#ifdef _DEBUG
void ShellcodeBuilder::SetVerbose(bool) {
}
void ShellcodeBuilder::Dump() const {
}
#endif // _DEBUG
}