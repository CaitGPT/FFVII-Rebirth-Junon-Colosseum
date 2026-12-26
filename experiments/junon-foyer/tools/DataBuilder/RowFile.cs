// "rows <spec.json> <built root> <rows.bin>": the spec's new rows, taken from the built tables, as the file the native mod
// adds to the game's tables in memory (native/src/tables.hpp reads it). Per table: its name, its columns (name, type, array),
// a row of the game's to check the hash with (the first row's cloneFrom), then the rows with every value. Names are text.
using System.Buffers.Binary;
using System.Text;
using System.Text.Json;

namespace TrainingDummy.DataBuilder;

internal static class RowFile
{
    public static void Write(string specPath, string builtRoot, string output)
    {
        var spec = JsonSerializer.Deserialize<Spec>(File.ReadAllText(specPath),
            new JsonSerializerOptions { PropertyNameCaseInsensitive = true, ReadCommentHandling = JsonCommentHandling.Skip });
        using var stream = new MemoryStream();
        using var w = new BinaryWriter(stream);
        void Text(string s) { var b = Encoding.UTF8.GetBytes(s ?? ""); w.Write(b.Length); w.Write(b); }
        w.Write(Encoding.ASCII.GetBytes("JCROWS01"));
        w.Write(spec.Tables.Count);
        foreach (var tableSpec in spec.Tables)
        {
            if (tableSpec.Rows.Any(r => r.CloneFrom == null)) throw new InvalidDataException($"{tableSpec.Asset}: only new rows can be added in memory");
            var t = DataTable.Load(Path.Combine(builtRoot, "End", "Content", tableSpec.Asset));
            ulong Hash(NameRef n)
            {
                var plain = t.Package.Names[n.Index].ToLowerInvariant();
                return CityHash.Hash64(plain.Any(c => c > 0x7f) ? Encoding.Unicode.GetBytes(plain) : Encoding.ASCII.GetBytes(plain)) + (ulong)n.Number;
            }
            void Element(int type, Value v)
            {
                switch (v)
                {
                    case NameValue n: Text(n.Name is { } name ? t.NameText(name) : ""); break;
                    case StringValue s: var b = Encoding.Unicode.GetBytes(s.Text ?? ""); w.Write(b.Length); w.Write(b); break;
                    case ScalarValue x: if (x.Bytes.Length != DataTable.SizeOf(type)) throw new InvalidDataException("scalar size"); w.Write(x.Bytes); break;
                    default: throw new InvalidDataException("value type");
                }
            }
            Text(Path.GetFileNameWithoutExtension(tableSpec.Asset));
            w.Write(t.Properties.Count);
            foreach (var p in t.Properties) { Text(t.NameText(p.Name)); w.Write(p.Type); w.Write((byte)(p.IsArray ? 1 : 0)); }
            var known = t.Keys[t.RowIndex(tableSpec.Rows[0].CloneFrom)].Name;
            Text(t.NameText(known)); w.Write(Hash(known));
            w.Write(tableSpec.Rows.Count);
            foreach (var r in tableSpec.Rows)
            {
                var i = t.RowIndex(r.Name);
                if (i < 0) throw new InvalidDataException($"{tableSpec.Asset}: no row {r.Name}");
                Text(r.Name); w.Write(Hash(t.Keys[i].Name));
                for (var c = 0; c < t.Properties.Count; c++)
                {
                    if (t.Entries[i][c] is ArrayValue a) { w.Write(a.Items.Count); foreach (var x in a.Items) Element(t.Properties[c].Type, x); }
                    else Element(t.Properties[c].Type, t.Entries[i][c]);
                }
            }
            Console.WriteLine($"{Path.GetFileNameWithoutExtension(tableSpec.Asset)}: {tableSpec.Rows.Count} rows of {t.Properties.Count} columns");
        }
        w.Flush();
        File.WriteAllBytes(output, stream.ToArray());
        Console.WriteLine($"{output}: {stream.Length} bytes");
    }
}
