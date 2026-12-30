// C#: تكلفة الشحن
using System;
using System.Collections.Generic;

public static class Shipping
{
    public class Parcel
    {
        public int Weight { get; }
        public Parcel(int weight) { Weight = weight; }
        public decimal Cost(decimal perKilo) => Weight * perKilo;
    }
    public static object echo(object v) => v;
    public static Parcel parcel(int items) => new Parcel(items * 2);
    public static Dictionary<string, object> plan(string city) =>
        city.Length > 0 ? new() { ["city"] = city, ["days"] = city == "فيينا" ? 1 : 3 } : throw new ArgumentException("المدينة مطلوبة");
}
