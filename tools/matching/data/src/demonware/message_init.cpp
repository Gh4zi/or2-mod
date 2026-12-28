// These alternative initializers duplicate four existing Steam addresses.
// Compile only in isolation to keep the strict link unambiguous.
#ifdef OR2_ISOLATED_MESSAGE_INIT
// VC71 x86. Keep the padding at offset 1 untouched.
namespace demonware
{
	struct message_header
	{
		unsigned char type;
		unsigned short version;
		unsigned int value;

		message_header* FUN_535ba0(unsigned int input);
		message_header* FUN_535e50();
	};

	message_header* message_header::FUN_535ba0(unsigned int input)
	{
		type = 20;
		version = 1;
		value = input;
		return this;
	}

	message_header* message_header::FUN_535e50()
	{
		type = 30;
		version = 1;
		return this;
	}

	struct words
	{
		unsigned int data[4];

		words* FUN_565b80();
	};

	words* words::FUN_565b80()
	{
		data[0] = 0;
		data[1] = 0;
		data[2] = 0;
		data[3] = 0;
		return this;
	}

	struct word
	{
		unsigned int value;

		word* FUN_566230(unsigned int input);
	};

	word* word::FUN_566230(unsigned int input)
	{
		value = input;
		return this;
	}
}
#endif
