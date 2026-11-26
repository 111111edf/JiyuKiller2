#pragma once
#include "asmjit/x86.h"
#include "libInjecter/base_config.h"
#include "libInjecter/base_export.h"
#include <span>
#ifndef DEFINE_BINOP
#define DEFINE_BINOP(NAME, ASM_OP)                                    \
void ShellcodeBuilder::Emit##NAME(x86::Gp dst, x86::Gp src) {         \
    guard(#ASM_OP " r, r");                                           \
    if (dst.size() != src.size())                                     \
        throw std::invalid_argument("Emit" #NAME ": size mismatch");  \
    emit_flags_guard_begin();                                         \
    asm_.ASM_OP(dst, src);                                            \
    emit_flags_guard_end();                                           \
}
#endif // !DEFINE_BINOP
using namespace asmjit;
namespace Shellcode {
// 变量存储位置 (寄存器, 栈槽)
enum class Storage { kReg, kStack };
// 返回值类型
enum class ReturnType : uint8_t { kVoid, kInt8, kInt16, kInt32, kInt64, kPtr, kFloat, kDouble };

enum class CallConv : uint8_t { kWin64, kSysV, kCdecl, kStdcall, kFastcall, kHost };
// 构造错误类型
enum class BuildError : uint8_t { kOk, kRegExhausted, kAlreadyBuilt, kUnboundLabel, kUnknownSymbol };

struct VariableHandle {
	x86::Gp reg;
	int     stack_off;
	Storage storage;
	bool    valid;
};
// 参数
struct Arg {
	enum class Kind
		: UCHAR { kImm, kReg, kMem, kSym } kind = Kind::kImm;
	uint64_t   imm = 0;
	x86::Gp     reg = {};
	x86::Mem    mem = {};
	std::string sym;
};
struct LabelHandle {
	uint32_t id			= 0;
	uint32_t generation = 0;
	bool	 valid		= false;
};

using RelocId = uint32_t;
using LabelMap = std::unordered_map<uint32_t, Label>;
class ShellcodeBuilder {
	// ── Asmjit 承载 ──
	CodeHolder           code_;
	x86::Assembler       asm_;
	bool                 built_ = false;   // 已 finalize，不能再 Emit
	Environment          env_;             // 目标架构/ABI

	// ── 变量表 ──
	struct VarSlot {
		Storage          storage;          // kReg / kStack
		x86::Gp          reg;              // storage == kReg 时有效
		int32_t          stack_off;        // storage == kStack 时有效（相对 RSP）
		size_t           size;
		bool             live;
	};
	std::unordered_map<std::string, VarSlot> vars_;
	std::vector<x86::Gp>                     free_regs_;         // 可分配的物理寄存器池
	std::vector<bool>                        used_regs_;         // 或 bitset，记录哪些被保护过
	int                                      stack_top_;         // 当前栈槽分配水位
	size_t                                   manual_push_count_; // 已压栈计数

	// ── 标签 ──
	uint32_t next_label_id_;
	LabelMap labels_;

	// ── 外部重定位 ──
	struct ExtSymbol {
		std::string name;
		uint64_t addr;
		uint32_t reloc_id;
	};
	std::vector<ExtSymbol>                   externals_;

	// ── 上下文/保护配置 ──
	bool                 auto_prologue_  = true;
	bool                 auto_epilogue_  = true;
	bool                 preserve_flags_ = false;
	std::vector<x86::Gp> saved_regs_;               // 用户显式要求保护的
	std::vector<uint8_t> final_bytes_;              // Build 后的产物缓存

	// ── 调试/日志（可选） ──
	bool   verbose_ = false;
	size_t instr_count_ = 0;
public:
	explicit ShellcodeBuilder(Arch arch = Arch::kX64);
	~ShellcodeBuilder();

	/// <summary>
	/// 重置状态
	/// </summary>
	void Reset() const;

	/// <summary>
	/// 生成字节流
	/// </summary>
	/// <param name="remotebase"></param>
	/// <returns></returns>
	BYTE* Build(uint64_t remotebase);

	/// <summary>
	/// 取当前代码长度
	/// </summary>
	/// <returns>代码长度</returns>
	UINT Size() const;
	
	bool IsBuilt() const;

	VariableHandle AddVariable(const std::string& name, uint64_t init, Storage = Storage::kReg);
	void RemoveVariable(const std::string& name);
	void SetVariable(const std::string& name, uint64_t value);
	VariableHandle GetVariable(const std::string& name) const;
	bool HasVariable(const std::string& name) const;

	void CallFunction(uint64_t fn_addr, CallConv cc, std::span<const Arg> args);
	x86::Gp CallFunctionRet(uint64_t fn_addr, CallConv cc, std::span<const Arg> args, ReturnType ret);
	void InvokeIndirect(x86::Mem fn_ptr, CallConv cc, std::span<const Arg> args);
	void EmitCallThunk(uint64_t fn_addr);   // 用户自己已摆好参数
	// 基本指令
	void EmitMov(x86::Gp dst, uint64_t imm);
	void EmitMov(x86::Gp dst, x86::Gp src);
	void EmitMov(x86::Mem dst, x86::Gp src);
	void EmitLea(x86::Gp dst, x86::Mem src);
	void EmitXor(x86::Gp dst, x86::Gp src);
	void EmitAdd(x86::Gp dst, x86::Gp src);
	void EmitSub(x86::Gp dst, x86::Gp src);
	void EmitAnd(x86::Gp dst, x86::Gp src);
	void EmitOr(x86::Gp dst, x86::Gp src);
	void EmitPush(x86::Gp r);
	void EmitPop(x86::Gp r);
	void EmitNop();
	void EmitInt3();
	void EmitRet();
	void EmitCmp(x86::Gp a, x86::Gp b);
	void EmitCmp(x86::Gp a, uint64_t imm);
	// --- 标签/跳转 ---
	LabelHandle NewLabel();
	void        BindLabel(LabelHandle h);
	void        Jmp(LabelHandle h);
	void        Jcc(x86::CondCode, LabelHandle);

	// --- 重定位/外部符号 ---
	RelocId RegisterExternal(std::string name, uint64_t addr);
	void    PatchExternal(RelocId, uint64_t new_addr);
	void    Relocate(uint64_t base);

	// --- 保护配置 ---
	void SetAutoPrologue(bool);
	void SetAutoEpilogue(bool);
	void ProtectRegisters(std::span<const x86::Gp>);
	void PreserveFlags(bool);

	// --- 调试 ---
#ifdef _DEBUG
	void SetVerbose(bool);
	void Dump() const;    // 打印已发射指令（借 Asmjit 的 formatter）
#endif // _DEBUG
private:
	// 私有辅助：所有 Emit* 的统一前置检查 + 计数 + 日志
	inline void guard(const char* op) {
		if (built_)
			throw std::logic_error(std::string("ShellcodeBuilder::") + op
									+ ": cannot emit after Build()");
		++instr_count_;
		if (verbose_)
			std::fprintf(stderr, "[emit] %s  (instr #%zu)\n", op, instr_count_);
	}

	// 私有辅助：preserve_flags_ 打开时，对"会改 EFLAGS"的指令前后插 pushfq/popfq
	inline void emit_flags_guard_begin() {
		if (preserve_flags_) asm_.pushfq();
	}
	inline void emit_flags_guard_end() {
		if (preserve_flags_) asm_.popfq();
	}
};
}