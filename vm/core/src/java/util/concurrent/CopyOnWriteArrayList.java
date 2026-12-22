package java.util.concurrent;

import java.util.ArrayList;
import java.util.Collection;
import java.util.Comparator;
import java.util.ListIterator;

/** An ArrayList behind one lock whose iterators walk a snapshot. */
public class CopyOnWriteArrayList<E> extends ArrayList<E> {
    public CopyOnWriteArrayList() {}
    public CopyOnWriteArrayList(Collection<? extends E> c) { super(c); }

    public synchronized E get(int i) { return super.get(i); }
    public synchronized E set(int i, E e) { return super.set(i, e); }
    public synchronized boolean add(E e) { return super.add(e); }
    public synchronized void add(int i, E e) { super.add(i, e); }
    public synchronized boolean addIfAbsent(E e) { return !contains(e) && add(e); }
    public synchronized boolean addAll(Collection<? extends E> c) { return super.addAll(c); }
    public synchronized E remove(int i) { return super.remove(i); }
    public synchronized boolean remove(Object o) { return super.remove(o); }
    public synchronized void clear() { super.clear(); }
    public synchronized int indexOf(Object o) { return super.indexOf(o); }
    public synchronized int lastIndexOf(Object o) { return super.lastIndexOf(o); }
    public synchronized Object[] toArray() { return super.toArray(); }
    public synchronized void sort(Comparator<? super E> c) { super.sort(c); }
    public synchronized ListIterator<E> listIterator(int start) {
        return java.util.Collections.unmodifiableList(new ArrayList<E>(this)).listIterator(start);
    }
}
