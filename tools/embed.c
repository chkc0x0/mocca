#include <stdio.h>
#include <stdlib.h>

#define mc_bytesPerRow 16

static const char Usage[] =
	"usage: embed <input> <output.cpp> <symbol> <namespace>\n";

int main(int argc, char** argv)
{
	if (argc != 5)
	{
		fputs(Usage, stderr);
		return 2;
	}

	const char* source = argv[1];
	const char* target = argv[2];
	const char* symbol = argv[3];
	const char* ns = argv[4];

	FILE* in = fopen(source, "rb");
	if (!in)
	{
		perror(source);
		return 1;
	}

	if (fseek(in, 0, SEEK_END) != 0)
	{
		perror(source);
		fclose(in);
		return 1;
	}
	long size = ftell(in);
	if (size < 0 || fseek(in, 0, SEEK_SET) != 0)
	{
		perror(source);
		fclose(in);
		return 1;
	}
	if (size == 0)
	{
		fprintf(stderr, "embed: %s is empty\n", source);
		fclose(in);
		return 1;
	}

	FILE* out = fopen(target, "w");
	if (!out)
	{
		perror(target);
		fclose(in);
		return 1;
	}

	fprintf(
		out,
		"\n"
		"#include \"text/EmbeddedFont.h\"\n"
		"\n"
		"namespace {\n"
		"\tconstexpr unsigned char k%sBytes[%zu] = {\n",
		symbol,
		size
	);

	unsigned char chunk[mc_bytesPerRow];
	size_t n;
	while ((n = fread(chunk, 1, sizeof chunk, in)) > 0)
	{
		fputs("\t\t", out);
		for (size_t i = 0; i < n; i++)
		{
			fprintf(out, i ? ", 0x%02x" : "0x%02x", chunk[i]);
		}
		fputs(",\n", out);
	}

	int failed = ferror(in);
	fclose(in);
	if (failed)
	{
		fprintf(stderr, "embed: error reading %s\n", source);
		fclose(out);
		return 1;
	}

	fprintf(
		out,
		"\t};\n"
		"}\n"
		"\n"
		"namespace %s {\n"
		"\tauto %s() -> std::span<const std::byte>\n"
		"\t{\n"
		"\t\treturn {\n"
		"\t\t\treinterpret_cast<const std::byte*>(k%sBytes),\n"
		"\t\t\tsizeof(k%sBytes),\n"
		"\t\t};\n"
		"\t}\n"
		"}\n",
		ns,
		symbol,
		symbol,
		symbol
	);

	if (fclose(out) != 0)
	{
		perror(target);
		return 1;
	}

	return 0;
}
